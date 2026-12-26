#include "hostio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>

#include "fat.h"
#include "fs.h"
#include "disk.h"
#include "block_cache.h"
#include "klog.h"

#define SECTOR_SIZE 512
#define CHECK(expr) do { if (!(expr)) fail(__LINE__, #expr); } while (0)

static FILE* disk;
static uint64_t disk_sectors;
static int selected_drive;
static int checks;

static void fail(int line, const char* expression) {
    fprintf(stderr, "FAIL line %d: %s\n", line, expression);
    exit(1);
}

static uint16_t get16(const uint8_t* p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static uint32_t get32(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static void put16(uint8_t* p, uint16_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static void put32(uint8_t* p, uint32_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24); }

uint32_t disk_boot(void) { return DISK_NONE; }
void disk_boot_volume(uint32_t* start, uint32_t* sectors) { *start = *sectors = 0; }
int disk_is_available(uint32_t d) { return d < 2; }
uint32_t disk_get_sector_count(void) { return (uint32_t)disk_sectors; }
void disk_select(uint32_t d) { selected_drive = (int)d; }
uint32_t disk_selected(void) { return (uint32_t)selected_drive; }

static int image_on_slave;
static int fail_data;   /* writes of sectors starting with '!' fail */

int disk_read_sector(uint32_t lba, uint8_t* buffer) {
    if (image_on_slave) {
        if (!selected_drive) {      /* bootable, but not a FAT volume */
            for (int i = 0; i < SECTOR_SIZE; i++) buffer[i] = 0;
            buffer[510] = 0x55; buffer[511] = 0xAA;
            return 0;
        }
    } else if (selected_drive) return -1;
    if (lba >= disk_sectors || host_seek(disk, (int64_t)lba * SECTOR_SIZE, SEEK_SET) != 0) return -1;
    return fread(buffer, 1, SECTOR_SIZE, disk) == SECTOR_SIZE ? 0 : -1;
}

int disk_write_sector(uint32_t lba, const uint8_t* buffer) {
    if (fail_data && buffer[0] == '!') return -1;
    if (selected_drive != image_on_slave || lba >= disk_sectors || host_seek(disk, (int64_t)lba * SECTOR_SIZE, SEEK_SET) != 0) return -1;
    if (fwrite(buffer, 1, SECTOR_SIZE, disk) != SECTOR_SIZE) return -1;
    fflush(disk); return 0;
}

int disk_read(uint32_t lba, uint32_t count, uint8_t* b) { for (; count; count--, lba++, b += 512) if (disk_read_sector(lba, b) != 0) return -1; return 0; }
int disk_write(uint32_t lba, uint32_t count, const uint8_t* b) { for (; count; count--, lba++, b += 512) if (disk_write_sector(lba, b) != 0) return -1; return 0; }
void klog(log_level_t level, const char* message) { (void)level; (void)message; }
void klog_info(const char* message) { (void)message; }
void klog_warn(const char* message) { (void)message; }
void klog_error(const char* message) { (void)message; }
void klog_debug(const char* message) { (void)message; }

typedef struct {
    fat_type_t type;
    uint8_t spc, fats;
    uint16_t reserved, root_entries;
    uint32_t total, fat_size, root_sectors, first_data, clusters, root_cluster;
} layout_t;

static void read_sector(uint32_t lba, uint8_t* data) { CHECK(disk_read_sector(lba, data) == 0); checks++; }
static void write_sector(uint32_t lba, uint8_t* data) { CHECK(disk_write_sector(lba, data) == 0); checks++; }

static layout_t layout(void) {
    uint8_t b[512]; layout_t l; read_sector(0, b);
    l.spc=b[13]; l.reserved=get16(b+14); l.fats=b[16]; l.root_entries=get16(b+17);
    l.total=get16(b+19); if (!l.total) l.total=get32(b+32);
    l.fat_size=get16(b+22); if (!l.fat_size) l.fat_size=get32(b+36);
    l.root_sectors=((uint32_t)l.root_entries*32+511)/512;
    l.first_data=l.reserved+l.fats*l.fat_size+l.root_sectors;
    l.clusters=(l.total-l.first_data)/l.spc;
    l.type=l.clusters<4085?FAT_TYPE_12:(l.clusters<65525?FAT_TYPE_16:FAT_TYPE_32);
    l.root_cluster=l.type==FAT_TYPE_32?(get32(b+44)&0x0FFFFFFF):0;
    return l;
}

static uint32_t raw_fat_get(const layout_t* l, uint32_t cluster) {
    uint8_t a[512], b[512];
    uint32_t off=l->type==FAT_TYPE_12?cluster+cluster/2:(l->type==FAT_TYPE_16?cluster*2:cluster*4);
    uint32_t sec=l->reserved+off/512, pos=off%512; read_sector(sec,a);
    if (l->type==FAT_TYPE_12) {
        uint16_t v; if (pos==511) { read_sector(sec+1,b); v=a[pos]|((uint16_t)b[0]<<8); } else v=a[pos]|((uint16_t)a[pos+1]<<8);
        return cluster&1?v>>4:v&0xFFF;
    }
    if (l->type==FAT_TYPE_16) return get16(a+pos);
    return get32(a+pos)&0x0FFFFFFF;
}

static void raw_fat_set_one(const layout_t* l, uint32_t base, uint32_t cluster, uint32_t value) {
    uint8_t a[512], b[512];
    uint32_t off=l->type==FAT_TYPE_12?cluster+cluster/2:(l->type==FAT_TYPE_16?cluster*2:cluster*4);
    uint32_t sec=base+off/512, pos=off%512; read_sector(sec,a);
    if (l->type==FAT_TYPE_12) {
        uint16_t old;
        if (pos==511) { read_sector(sec+1,b); old=a[pos]|((uint16_t)b[0]<<8); old=cluster&1?(old&15)|(value<<4):(old&0xF000)|(value&0xFFF); a[pos]=(uint8_t)old; b[0]=(uint8_t)(old>>8); write_sector(sec+1,b); }
        else { old=a[pos]|((uint16_t)a[pos+1]<<8); old=cluster&1?(old&15)|(value<<4):(old&0xF000)|(value&0xFFF); put16(a+pos,old); }
    } else if (l->type==FAT_TYPE_16) put16(a+pos,(uint16_t)value);
    else put32(a+pos,(get32(a+pos)&0xF0000000)|(value&0x0FFFFFFF));
    write_sector(sec,a);
}

static void raw_fat_set(const layout_t* l, uint32_t cluster, uint32_t value) {
    for (uint32_t i=0;i<l->fats;i++) raw_fat_set_one(l,l->reserved+i*l->fat_size,cluster,value);
}

static int raw_is_eoc(const layout_t* l, uint32_t c) { return c >= (l->type==FAT_TYPE_12?0xFF8:(l->type==FAT_TYPE_16?0xFFF8:0x0FFFFFF8)); }

static void sfn(const char* input, char out[11]) {
    int i=0,p=0; for(i=0;i<11;i++) out[i]=' '; i=0;
    while(input[p]&&input[p]!='.'&&i<8){char c=input[p++];out[i++]=c>='a'&&c<='z'?c-32:c;}
    while(input[p]&&input[p]!='.')p++;
    if(input[p]=='.')p++;
    i=8;
    while(input[p]&&i<11){char c=input[p++];out[i++]=c>='a'&&c<='z'?c-32:c;}
}

static uint32_t raw_root_entry_cluster(const layout_t* l, const char* name) {
    char wanted[11]; uint8_t sec[512]; uint32_t c=l->root_cluster; sfn(name,wanted);
    for(int index=0;index<512;index++) {
        uint32_t sector, offset;
        if(l->type!=FAT_TYPE_32){if((uint32_t)index>=l->root_entries)break;sector=l->reserved+l->fats*l->fat_size+(uint32_t)index/16;offset=((uint32_t)index%16)*32;}
        else { if(index && ((uint32_t)index%(l->spc*16)==0)){c=raw_fat_get(l,c);if(raw_is_eoc(l,c))break;} uint32_t in=(uint32_t)index%(l->spc*16);sector=l->first_data+(c-2)*l->spc+in/16;offset=(in%16)*32; }
        read_sector(sector,sec); if(sec[offset]==0)break; if(sec[offset]==0xE5||sec[offset+11]==0x0F)continue;
        int match=1;for(int j=0;j<11;j++)if((char)sec[offset+j]!=wanted[j])match=0;
        if(match)return get16(sec+offset+26)|(l->type==FAT_TYPE_32?((uint32_t)get16(sec+offset+20)<<16):0);
    }
    return 0;
}

static void fill_pattern(uint8_t* p, uint32_t n, uint32_t seed) { for(uint32_t i=0;i<n;i++)p[i]=(uint8_t)((i*37+seed*13)^(i>>3)); }
static int equal_bytes(const uint8_t* a,const uint8_t* b,uint32_t n){for(uint32_t i=0;i<n;i++)if(a[i]!=b[i])return 0;return 1;}

static void exercise(fat_type_t expected) {
    layout_t l=layout(); CHECK(l.type==expected); fat_init(); CHECK(fat_available()); CHECK(fat_get_type()==expected);
    uint32_t cluster_bytes=l.spc*512, big_size=cluster_bytes*37+123, got=0;
    uint8_t* input=malloc(big_size),*output=malloc(big_size); CHECK(input&&output); fill_pattern(input,big_size,7);
    uint32_t total0,used0,free0,total1,used1,free1; fat_get_disk_info(&total0,&used0,&free0);
    CHECK(fat_create("BIGFILE.BIN",(char*)input,big_size)==0); CHECK(fat_read("BIGFILE.BIN",(char*)output,&got,big_size)==0); CHECK(got==big_size); CHECK(equal_bytes(input,output,big_size));
    uint32_t first=raw_root_entry_cluster(&l,"BIGFILE.BIN"); CHECK(first>=2); CHECK(fat_delete("BIGFILE.BIN")==0);
    fat_get_disk_info(&total1,&used1,&free1); CHECK(total1==total0); CHECK(used1==used0); CHECK(free1==free0);
    CHECK(fat_create("REUSED.BIN",(char*)input,big_size)==0); CHECK(raw_root_entry_cluster(&l,"REUSED.BIN")==first); CHECK(fat_delete("REUSED.BIN")==0);

    CHECK(fat_mkdir("MANY")==0); CHECK(fat_chdir("MANY")==0);
    char name[16]; uint8_t data[96],readback[96];
    for(int i=0;i<96;i++){snprintf(name,sizeof(name),"F%06d.DAT",i);fill_pattern(data,sizeof(data),(uint32_t)i);CHECK(fat_create(name,(char*)data,sizeof(data))==0);}
    void* entries=0;int count=0;CHECK(fat_list(&entries,&count)==0);CHECK(count==98);
    for(int i=0;i<96;i+=11){snprintf(name,sizeof(name),"F%06d.DAT",i);got=0;fill_pattern(data,sizeof(data),(uint32_t)i);CHECK(fat_read(name,(char*)readback,&got,sizeof(readback))==0);CHECK(got==sizeof(data));CHECK(equal_bytes(data,readback,sizeof(data)));}
    for(int i=0;i<96;i+=2){snprintf(name,sizeof(name),"F%06d.DAT",i);CHECK(fat_delete(name)==0);}
    for(int i=0;i<48;i++){snprintf(name,sizeof(name),"R%06d.DAT",i);fill_pattern(data,sizeof(data),(uint32_t)(i+200));CHECK(fat_create(name,(char*)data,sizeof(data))==0);}
    CHECK(fat_list(&entries,&count)==0);CHECK(count==98);
    fat_init();CHECK(fat_chdir("MANY")==0);got=0;fill_pattern(data,sizeof(data),247);CHECK(fat_read("R000047.DAT",(char*)readback,&got,sizeof(readback))==0);CHECK(got==sizeof(data));CHECK(equal_bytes(data,readback,sizeof(data)));
    free(input);free(output);checks+=30;
}

static int listed(const char* name) {
    void* entries; int count, hits = 0;
    CHECK(fat_list(&entries, &count) == 0);
    fs_file_info_t* f = entries;
    for (int i = 0; i < count; i++) if (strcmp(f[i].name, name) == 0) hits++;
    return hits;
}

/* Long names: create, list, read, aliases, delete, reuse, and the limits. */
/* The sectors after the FATs, for changes that only another system makes. how: how many entries were changed. */
static int raw_entries(int (*change)(uint8_t* entry, const void* a, const void* b), const void* a, const void* b) {
    uint8_t sector[512];
    int changed = 0;
    layout_t l = layout();
    for (uint32_t s = l.reserved + l.fats * l.fat_size; s < l.first_data + 4000 && s < disk_sectors; s++) {
        int here = 0;
        read_sector(s, sector);
        for (int i = 0; i < 512; i += 32) here += change(sector + i, a, b);
        if (here) write_sector(s, sector);
        changed += here;
    }
    block_cache_invalidate();
    return changed;
}
static int is_short(uint8_t* e, const void* name, const void* unused) { (void)unused; return memcmp(e, name, 11) == 0; }
static int new_short(uint8_t* e, const void* from, const void* to) { if (memcmp(e, from, 11) != 0) return 0; memcpy(e, to, 11); return 1; }
static int new_unit(uint8_t* e, const void* from, const void* to) {
    static const uint8_t at[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
    if (e[11] != 0x0F || e[0] == 0xE5 || !e[0]) return 0;
    for (int i = 0; i < 13; i++) if (memcmp(e + at[i], from, 2) == 0) { memcpy(e + at[i], to, 2); return 1; }
    return 0;
}

static int raw_short_name(const char* name) { return raw_entries(is_short, name, 0); }
static int raw_rename(const char* from, const char* to) { return raw_entries(new_short, from, to); }
static int raw_unit(uint16_t from, uint16_t to) { return raw_entries(new_unit, &from, &to); }

static void long_names(void) {
    static const char* one = "A rather long file name, version 2.final.text";
    static const char* two = "A rather long file name, version 3.final.text";
    char longest[256], out[64], name[64];
    uint32_t got, total, used0, used1, spare;
    fat_init(); CHECK(fat_chdir("/") == 0);
    CHECK(fat_mkdir("Long directory name") == 0); CHECK(fat_chdir("Long directory name") == 0);
    fat_get_disk_info(&total, &used0, &spare);

    CHECK(fat_create(one, "one", 3) == 0); CHECK(fat_create(two, "two", 3) == 0);
    CHECK(listed(one) == 1); CHECK(listed(two) == 1);
    CHECK(fat_read("a RATHER long FILE name, version 2.FINAL.text", out, &got, sizeof(out)) == 0 && got == 3 && out[0] == 'o');
    CHECK(fat_read("ARATHE~2.TEX", out, &got, sizeof(out)) == 0 && out[0] == 't');     /* the alias */
    CHECK(fat_read("A rather.tex", out, &got, sizeof(out)) != 0);                        /* no truncated matches */
    CHECK(fat_create(one, "uno", 3) == 0); CHECK(listed(one) == 1);

    for (int i = 0; i < 40; i++) {                   /* runs across clusters */
        snprintf(name, sizeof(name), "numbered entry with a long name %02d.data", i);
        CHECK(fat_create(name, "x", 1) == 0);
    }
    for (int i = 0; i < 40; i += 2) {
        snprintf(name, sizeof(name), "numbered entry with a long name %02d.data", i);
        CHECK(fat_delete(name) == 0); CHECK(listed(name) == 0);
    }
    for (int i = 1; i < 40; i += 2) {
        snprintf(name, sizeof(name), "numbered entry with a long name %02d.data", i);
        CHECK(listed(name) == 1); CHECK(fat_delete(name) == 0);
    }

    for (int i = 0; i < 255; i++) longest[i] = (char)('a' + i % 26);
    longest[255] = 0;
    CHECK(fat_create(longest, "max", 3) == 0); CHECK(listed(longest) == 1); CHECK(fat_delete(longest) == 0);
    CHECK(fat_create("bad:name.txt", "x", 1) != 0); CHECK(fat_create("trailing dot.", "x", 1) != 0);
    CHECK(fat_create(".hidden", "h", 1) == 0); CHECK(listed(".hidden") == 1); CHECK(fat_delete(".hidden") == 0);

    /* Cyrillic; case does not count here either */
    static const char* letter = "Писмо.txt";
    CHECK(fat_create(letter, "da", 2) == 0); CHECK(listed(letter) == 1);
    CHECK(fat_read("пИсмо.TXT", out, &got, sizeof(out)) == 0 && got == 2 && out[0] == 'd');
    CHECK(raw_short_name("_____~1 TXT") == 1 && fat_read("_____~1.txt", out, &got, sizeof(out)) == 0);        /* one _ for a letter */
    CHECK(fat_create("Писма.txt", "second", 6) == 0 && fat_read("ПИСМА.txt", out, &got, sizeof(out)) == 0 && got == 6 && listed(letter) == 1);
    CHECK(fat_delete("писма.txt") == 0 && fat_delete(letter) == 0 && listed(letter) == 0);

    /* Characters of three and four bytes, the latter two units on the disk; a run that ends with an entry; damaged names. */
    static const char* const others[] = { "€ 100.txt", "\xE6\x96\x87.txt", "a \xF0\x9F\x98\x80.txt", "двама братя", "двама братя\xF0\x9F\x98\x80", "дванадесет б" "\xF0\x9F\x98\x80" };
    for (int i = 0; i < 6; i++) CHECK(fat_create(others[i], "x", 1) == 0 && listed(others[i]) == 1);
    for (int i = 0; i < 6; i++) CHECK(fat_rename(others[i], "друго име") == 0 && listed(others[i]) == 0 && listed("друго име") == 1 && fat_rename("друго име", others[i]) == 0);
    for (int i = 0; i < 6; i++) CHECK(fat_delete(others[i]) == 0 && listed(others[i]) == 0);
    CHECK(fat_create("\xCF\xE8\xF1", "x", 1) != 0 && fat_create("a\xC0\xAF" "b", "x", 1) != 0 && fat_create("a\xED\xA0\x80", "x", 1) != 0 && fat_create("a\xC2\x80", "x", 1) != 0);
    for (int i = 0; i < 127; i++) memcpy(longest + 2 * i, "я", 2);
    longest[254] = 'z'; longest[255] = 0;
    CHECK(fat_create(longest, "max", 3) == 0 && listed(longest) == 1 && fat_delete(longest) == 0);

    /* What others wrote: 8.3 names with letters of DOS, half a pair, and more bytes than a name has here. */
    CHECK(fat_create("DOS.TXT", "dos", 3) == 0 && raw_rename("DOS     TXT", "\x8F\x88\x91\x9C\x8C\x8E  TXT") == 1 && listed("ПИСЬМО.TXT") == 1);
    CHECK(fat_read("письмо.txt", out, &got, sizeof(out)) == 0 && got == 3 && fat_delete("Письмо.TXT") == 0);
    CHECK(fat_create("DOS.TXT", "dos", 3) == 0 && raw_rename("DOS     TXT", "\x05\xFE      \xF0  ") == 1 && listed("х?.Ё") == 1 && fat_delete("Х?.ё") == 0);
    CHECK(fat_create("a \xF0\x9F\x98\x80.txt", "x", 1) == 0 && raw_unit(0xDE00, 0x41) == 1 && listed("A_~1.TXT") == 1 && fat_delete("a_~1.txt") == 0);
    for (int i = 0; i < 82; i++) memcpy(longest + 3 * i, "€", 3);
    strcpy(longest + 246, "QQQQQQ");
    CHECK(fat_create(longest, "x", 1) == 0 && raw_unit('Q', 0x20AC) == 1 && raw_unit('Q', 0x20AC) == 1 && listed(longest) == 0 && listed("______~1") == 1 && fat_delete("______~1") == 0);

    CHECK(fat_delete(one) == 0); CHECK(fat_delete(two) == 0);
    fat_get_disk_info(&total, &used1, &spare);
    CHECK(used1 >= used0);                           /* the directory may have grown */
    CHECK(fat_chdir("..") == 0); CHECK(fat_rmdir("Long directory name") == 0); CHECK(listed("Long directory name") == 0);

    /* New names: short to long and back, another spelling, folders; the content stays. */
    CHECK(fat_create("a.txt", "same", 4) == 0 && fat_create("b.txt", "other", 5) == 0 && fat_mkdir("dir") == 0);
    CHECK(fat_rename("a.txt", "b.txt") != 0 && fat_rename("a.txt", "dir") != 0 && fat_rename("none", "c") != 0 && fat_rename("a.txt", "x:y") != 0);
    CHECK(fat_rename("a.txt", "A much longer name.text") == 0 && listed("a.txt") == 0 && listed("A much longer name.text") == 1);
    CHECK(fat_rename("A much longer name.text", "a MUCH longer name.text") == 0 && listed("a MUCH longer name.text") == 1);
    CHECK(fat_rename("a MUCH longer name.text", "a.txt") == 0 && listed("a MUCH longer name.text") == 0);
    CHECK(fat_rename("a.txt", "A.TXT") == 0 && fat_read("a.txt", out, &got, sizeof(out)) == 0 && got == 4 && memcmp(out, "same", 4) == 0);
    CHECK(fat_chdir("dir") == 0 && fat_create("in", "in", 2) == 0 && fat_rename(".", "x") != 0 && fat_rename("..", "x") != 0 && fat_chdir("..") == 0);
    CHECK(fat_rename("dir", "The folder") == 0 && fat_chdir("dir") != 0 && fat_chdir("The folder") == 0 && fat_delete("in") == 0 && fat_chdir("..") == 0);
    CHECK(fat_rmdir("The folder") == 0 && fat_delete("a.txt") == 0 && fat_delete("b.txt") == 0);
    /* A failed overwrite leaves the old content alone. */
    CHECK(fat_create("keep.txt", "precious", 8) == 0);
    fail_data = 1; CHECK(fat_create("keep.txt", "!new", 4) != 0); fail_data = 0;
    CHECK(fat_read("keep.txt", out, &got, sizeof(out)) == 0 && got == 8 && memcmp(out, "precious", 8) == 0);
    got = 0; CHECK(fat_read("keep.txt", out, &got, 4) != 0 && got == 8);   /* "exists but too large" */
    got = 99; CHECK(fat_read("absent", out, &got, 4) != 0 && got == 99);
    CHECK(fat_delete("keep.txt") == 0);
    CHECK(fat_mkdir("empty") == 0); CHECK(fat_chdir("empty") == 0);
    CHECK(fat_rmdir(".") != 0); CHECK(fat_rmdir("..") != 0);
    CHECK(fat_chdir("..") == 0); CHECK(listed("empty") == 1); CHECK(fat_rmdir("empty") == 0);
    /* An 8.3 name keeps its small letters, if a part of it has only those. */
    CHECK(fat_create("small.TXT", "s", 1) == 0 && listed("small.TXT") == 1 && fat_read("SMALL.txt", out, &got, sizeof(out)) == 0);
    CHECK(fat_create("SMALL.txt", "again", 5) == 0 && listed("small.TXT") == 1 && fat_delete("Small.Txt") == 0);
    CHECK(fat_create("Mixed.c", "m", 1) == 0 && listed("MIXED.c") == 1 && fat_delete("mixed.c") == 0);
    /* Appending in odd-sized pieces and reading at any offset, across clusters. */
    {
        enum { TOTAL = 70001, PIECE = 777 };
        uint8_t* want = malloc(TOTAL + 8000), * back = malloc(TOTAL + 8000);
        uint32_t cur = TOTAL;                       /* the file's size as writes extend it */
        CHECK(want && back); fill_pattern(want, TOTAL, 7);
        CHECK(fat_create("grow.bin", "", 0) == 0);
        for (uint32_t at = 0; at < TOTAL; at += PIECE)
            CHECK(fat_append("grow.bin", (char*)want + at, TOTAL - at < PIECE ? TOTAL - at : PIECE) == 0);
        CHECK(fat_append("grow.bin", "", 0) == 0);
        CHECK(fat_read("grow.bin", (char*)back, &got, TOTAL) == 0 && got == TOTAL && memcmp(back, want, TOTAL) == 0);
        static const uint32_t offs[] = { 0, 1, 511, 512, 513, 4095, 4096, 33333, 69999 }, lens[] = { 1, 700, 5000, 70001 };
        for (unsigned i = 0; i < sizeof(offs) / sizeof(offs[0]); i++)
            for (unsigned j = 0; j < sizeof(lens) / sizeof(lens[0]); j++) {
                uint32_t n = TOTAL - offs[i] < lens[j] ? TOTAL - offs[i] : lens[j];
                CHECK(fat_read_at("grow.bin", offs[i], (char*)back, lens[j]) == (int)n && memcmp(back, want + offs[i], n) == 0);
            }
        CHECK(fat_read_at("grow.bin", TOTAL, (char*)back, 10) == 0);
        CHECK(fat_read_at("absent", 0, (char*)back, 10) == -1);
        /* Replacing bytes in the middle, across cluster edges, and running past the end. */
        static const uint32_t at[] = { 0, 3, 511, 512, 4090, 33333, 69000 }, cut[] = { 1, 600, 5000 };
        for (unsigned i = 0; i < sizeof(at) / sizeof(at[0]); i++)
            for (unsigned j = 0; j < sizeof(cut) / sizeof(cut[0]); j++) {
                uint8_t patch[5000]; fill_pattern(patch, cut[j], 100 + i * 7 + j);
                CHECK(fat_write_at("grow.bin", at[i], (char*)patch, cut[j]) == 0);
                memcpy(want + at[i], patch, cut[j]);
                if (at[i] + cut[j] > cur) cur = at[i] + cut[j];
            }
        CHECK(fat_read("grow.bin", (char*)back, &got, cur) == 0 && got == cur && memcmp(back, want, cur) == 0);
        { uint8_t tail[3000]; fill_pattern(tail, sizeof(tail), 5);
          CHECK(fat_write_at("grow.bin", cur - 1000, (char*)tail, sizeof(tail)) == 0);
          memcpy(want + cur - 1000, tail, sizeof(tail)); cur += 2000;
          CHECK(fat_read("grow.bin", (char*)back, &got, cur) == 0 && got == cur && memcmp(back, want, cur) == 0);
          CHECK(fat_write_at("grow.bin", cur + 1, "x", 1) == -1);       /* a gap is refused */
          CHECK(fat_write_at("absent", 0, "x", 1) == -1); }
        CHECK(fat_append("absent", "x", 1) == -1);
        CHECK(fat_read_at("empty-dir-check", 0, (char*)back, 1) == -1);
        CHECK(fat_delete("grow.bin") == 0);
        free(want); free(back);
    }
    CHECK(fat_create("Kept long name.txt", "kept", 4) == 0);          /* stays for fsck */
    checks += 30;
}

static void corrupt(fat_type_t expected) {
    layout_t l=layout(); fat_init(); CHECK(fat_get_type()==expected); uint32_t bytes=l.spc*512, size=bytes*4; uint8_t* data=malloc(size),* out=malloc(size);uint32_t got,first;CHECK(data&&out);fill_pattern(data,size,91);
    CHECK(fat_create("LOOP.BIN",(char*)data,size)==0);first=raw_root_entry_cluster(&l,"LOOP.BIN");CHECK(first>=2);raw_fat_set(&l,first,first);block_cache_invalidate();got=0;CHECK(fat_read("LOOP.BIN",(char*)out,&got,size)!=0);
    CHECK(fat_create("SHORT.BIN",(char*)data,size)==0);first=raw_root_entry_cluster(&l,"SHORT.BIN");CHECK(first>=2);raw_fat_set(&l,first,l.type==FAT_TYPE_12?0xFFF:(l.type==FAT_TYPE_16?0xFFFF:0x0FFFFFFF));block_cache_invalidate();got=0;CHECK(fat_read("SHORT.BIN",(char*)out,&got,size)!=0);
    CHECK(fat_create("BAD.BIN",(char*)data,size)==0);first=raw_root_entry_cluster(&l,"BAD.BIN");CHECK(first>=2);raw_fat_set(&l,first,l.type==FAT_TYPE_12?0xFF7:(l.type==FAT_TYPE_16?0xFFF7:0x0FFFFFF7));block_cache_invalidate();got=0;CHECK(fat_read("BAD.BIN",(char*)out,&got,size)!=0);
    free(data);free(out);checks+=12;
}

int main(int argc,char**argv){if(argc!=4){fprintf(stderr,"usage: %s IMAGE TYPE exercise|corrupt\n",argv[0]);return 2;}disk=fopen(argv[1],"r+b");if(!disk){perror(argv[1]);return 2;}CHECK(host_seek(disk,0,SEEK_END)==0);disk_sectors=(uint64_t)host_tell(disk)/512;selected_drive=0;block_cache_init();fat_type_t expected=(fat_type_t)atoi(argv[2]);if(argv[3][0]=='s'){image_on_slave=1;fat_init();CHECK(fat_available());CHECK(fat_get_type()==expected);}else if(argv[3][0]=='e'){exercise(expected);long_names();}else corrupt(expected);printf("PASS FAT%d %s (%d checks)\n",expected,argv[3],checks);fclose(disk);return 0;}
