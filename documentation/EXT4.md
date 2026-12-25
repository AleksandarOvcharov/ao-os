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
| `volume.c` | the superblock, which flags are accepted, reading and writing bytes of a block |
| `inode.c` | an inode; which block of the disk holds block N of a file (extents, or the block lists of ext2 and ext3) |
| `dir.c` | names, listing, the current directory, symbolic links |
| `file.c` | reading files |
| `write.c` | creating, writing, renaming, deleting: each as one or several changes |
| `journal.c` | a change: collected in memory, written to the journal, then to its place; and finishing one after a power cut |
| `alloc.c` | which blocks and inodes are free |
| `node.c` | adding blocks to the end of a file and taking them away |
| `entry.c` | putting names into directories and taking them out |
| `format.c` | an empty volume, for the installer |
| `checksum.c` | crc32c and crc16 of all that is written |

`kernel/fs/removable.c` mounts a disk on USB at `/usb`, `/usb2` or `/usb3`: its first volume that is FAT or ext4, the EFI partition last.
The computer's own drives are left alone, unless AO OS runs from one.

## Rules

- Nothing on the disk is trusted: every block number, length and count is checked before it is used, and every loop has an end.
- A volume with a flag in `incompat` that the driver does not know is not mounted.
- After every change the volume is as if it had been unmounted: a stick can be pulled out at any time.
- A volume that was not unmounted cleanly is finished from its journal, whether Linux or AO OS left it so. If that is not possible it is not mounted.
- A volume with a flag that only matters for writing (`ro_compat`) and that the driver does not know is mounted for reading only.
- Text is Windows-1251 inside AO OS and UTF-8 on the disk. A character that the page does not have is shown as `?`, and the file opens under that name.

## Steps

1. **Reading** - done.
2. **Writing, with the journal** - done.
3. **AO OS on ext4** - done.
4. **Owners and permissions** - done.

## AO OS on ext4

`install` offers it as the fourth file system. AO OS's place on the disk (all of it, or its partition) is then:

| Sectors | |
|---------|---|
| 0-2047 | the boot loader and the kernel, as always; reserved sectors of the FAT volume |
| -32767 | the rest of a FAT16 volume of 16 MB with the UEFI loader, at `/boot` |
| 32768- | ext4, at `/` |

The kernel looks for ext4 where the FAT volume says that it ends, but only inside AO OS's own place: what comes after that belongs to somebody else.
There is no partition of its own for it, so AO OS never has to guess whose a partition next to it is. Linux opens it with
`mount -o loop,offset=$(( (START + 32768) * 512 )) /dev/DISK /mnt`, START being the first sector of AO OS's partition (0 without a table).

`format.c` makes the volume: blocks of 4 KB, every group with its own maps and inodes, and a journal of 4 to 32 MB.

## Users, owners and permissions

Without `/etc/users` there are no users: nobody logs in, and everything runs as user 0, who may do everything. `user add ana` makes that file, asks for
a password for `root` (user 0) and one for `ana`, and from then on the computer asks who is there when it starts.

- **Users** (`kernel/user/`): numbers from 1000 up. `/etc/users` can only be read by root; of a password it has 16 random bytes and what 50000 rounds of
  PBKDF2-HMAC-SHA256 make of both. Home folders are `/home/NAME`, closed to others; that of root is `/user`.
- **Processes** have the user and the home folder of their parent. A program finds the folder with `ao_chdir("")`.
- **Files**: `inode_may()` looks at the owner and the mode for each folder on the way and for the file. New files belong to who makes them, with 0644, and
  folders with 0755. `stat` shows both, the owner can use `chmod`, and root `chown`. A group is only its user's own.
- **Other limits** of users who are not root: no `install`, `mount` and `user add`, no ending of programs of others, no shared memory with them, no writing to `/boot`.

What it does not do:

- `/tmp` and disks on USB are open to everyone. On USB the owners are those of another computer; new files there get the owner of their folder.
- Who starts the computer from another stick, or takes the disk out, can read everything: nothing is encrypted.
- Programs run if they can be read; the bits for running and for setuid mean nothing.
- The settings of the desktop (`/etc/aode.cfg`) are for all users, and only root can change them.

## How a change is written

1. Data goes into blocks that are free on the disk. Nothing refers to them yet. (Bytes inside a file that are replaced are written in place, as in Linux.)
2. Everything else - inodes, maps of free blocks, groups, directories, the superblock - is changed in memory (`change()`), at most 60 blocks.
3. `commit()`: the mark `needs_recovery` in the superblock; the start of the journal; the changed blocks and all but the first sectors of the descriptor and
   the commit block; flush; those two sectors; flush. **From here on it has happened.** Then the blocks to their places, flush, the journal is empty, flush, the mark goes.

A superblock is two sectors, and its checksum is in the second. AO OS writes only the first: four bytes that nobody reads (the end of the name of the last mount point)
are chosen so that the checksum stays right. So a power cut cannot leave half a superblock.

A new file, or the new contents of an old one, are made in an inode without a name. The superblock has its number (`s_last_orphan`) while it takes more than one change,
so after a power cut it is found and given back. The last change gives it the name, or exchanges what is in the two inodes. Deleting is the same in the other direction.
A file written with `ao_write` in many pieces is as long after a power cut as what had been written until then.

`make test-ext4` cuts the power after every single write of ten kinds of change, also with the writes since the last flush in another order,
and lets AO OS and `e2fsck` finish it: about 5000 cuts.

## Limits

- ext2 (no journal) and ext3 (no extents) are for reading only, and so are volumes with `bigalloc`, quotas, `mmp`, `verity` or `casefold`, and one in which Linux crashed
  while deleted files were still open.
- Blocks of 1 to 4 KB, volumes up to 2 TB, files up to 4 GB for reading and 2 GB for writing, 512 names in a listing (all can be opened).
- Holes in files are not filled. Files with extended attributes in a block of their own are not deleted. Linux's fast commits are not read.
- A folder with an index (`dir_index`) loses it when a name is added; `e2fsck -D` makes it again. Not possible with those of tens of thousands of files.
- No encrypted files, no data inside inodes (`inline_data`), no `meta_bg`. Checksums are checked before something is changed, not when reading.
