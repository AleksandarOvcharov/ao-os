# ext4 in AO OS

One driver for ext2, ext3 and ext4: they share the same layout, and what differs is switched on by flags in the superblock.

## Where it is

```
programs, shell          ao_open, cat, ls
kernel/fs/fs.c           one lock for all file systems
kernel/fs/vfs/           finds the mount; calls its vfs_ops_t
kernel/fs/fat/           kernel/fs/ext4/
kernel/drivers/storage/  block_cache.c, partition.c (MBR and GPT), disk.c
```

| File | What it does |
|------|--------------|
| `volume.c` | the superblock, which flags are accepted, where the inode tables are, reading bytes of a block |
| `inode.c` | an inode; which block of the disk holds block N of a file (extents, or the block lists of ext2 and ext3) |
| `dir.c` | names, listing, the current directory, symbolic links |
| `file.c` | reading files |

`kernel/fs/removable.c` mounts a disk on USB at `/usb`, `/usb2` or `/usb3`: its first volume that is FAT or ext4, the EFI partition last.
The computer's own drives are left alone.

## Rules

- Nothing on the disk is trusted: every block number, length and count is checked before it is used, and every loop has an end.
- A volume with a flag in `incompat` that the driver does not know is not mounted.
- A volume that was not unmounted cleanly (`needs_recovery`) is not mounted: what is in its journal only would be missing.
- Text is Windows-1251 inside AO OS and UTF-8 on the disk. A character that the page does not have is shown as `?`, and the file opens under that name.

## Steps

1. **Reading** - done.
2. **Writing, with the journal.** `journal.c`: read it after a crash, then write to it. A change to the file system (inode, bitmap, group,
   directory) is collected in memory, written to the journal with its checksum, and only then to its place. `alloc.c`: blocks and inodes from the bitmaps.
   Checksums (crc32c) of everything that is written. Needs a way to empty the drive's own cache. Tests cut the power after every single write
   and let `e2fsck` look at the result.
3. **AO OS on ext4**: a small FAT partition for UEFI and the kernel, and ext4 for the rest.
4. **Owners and permissions**, which need users first.

## Limits

- Reading only. Blocks of 1 to 4 KB, volumes up to 2 TB, the first 4 GB of a file, 512 names in a listing (all can be opened).
- No encrypted files, no data inside inodes (`inline_data`), no `meta_bg`.
- Checksums are not checked.
