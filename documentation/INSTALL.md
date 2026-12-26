# Installing AO OS

- [In QEMU](#in-qemu)
- [On a laptop or PC, from a USB stick](#on-a-laptop-or-pc-from-a-usb-stick)
- [The installer](#the-installer)
- [Which filesystem](#which-filesystem)
- [What works on real hardware](#what-works-on-real-hardware)

## In QEMU

`make run` starts AO OS from `ao-os.iso`, a disk image of 64 MB. Type `install` to keep your files: the installer formats that
same image and restarts. From then on `make run` starts the installed system.

`make` writes the image again when something in the source changed, and an installation in it is lost. To keep one, copy
the image:

```bash
cp ao-os.iso my-disk.img
qemu-system-x86_64 -drive file=my-disk.img,format=raw -netdev user,id=n0 -device ne2k_pci,netdev=n0 -m 64
```

## On a laptop or PC, from a USB stick

> AO OS has only been tested in QEMU. Try it on a computer whose data you do not need, or have a copy.

1. Build the image with `make usb`. It is called `ao-os-usb.img`, and starts with BIOS and with UEFI.
2. Write it to a stick as it is: with Rufus in DD mode, balenaEtcher, or `dd`. **This erases the stick.**
3. Switch Secure Boot off in the firmware's settings, because the loader is not signed.
4. Choose the stick in the firmware's boot menu.

AO OS then runs from the stick, keeps its files there, and leaves the computer's own disk alone. There is one exception: if
that disk has AO OS on it too, the system on the disk is used, and `install` writes there.

## The installer

Start it with `install`, or with "Reinstall" in the boot menu. It asks:

1. **Where to**, if there is a choice:
   - the disk AO OS started from;
   - the computer's internal storage (eMMC, NVMe or SATA). **This erases everything on it, Windows included**;
   - free space on the internal storage. AO OS gets a partition of its own and the others stay. This needs UEFI and at
     least 64 MB in one piece.
2. **The filesystem**, see below.
3. **Whether you are sure.** Nothing has been written up to here.
4. **Whether the desktop starts at boot.** `aode boot on` or `off` changes it later.

Then it copies the system and restarts.

To install beside another system, first make the free space in that system, and have a copy of your files. Which system
starts is chosen in the firmware's boot menu.

## Which filesystem

| | Good for | Limits |
|--|----------|--------|
| **FAT16** | the recommended choice for the 64 MB image; other systems read it | no users or permissions |
| **ext4** | real use: files survive a power cut, and there are users and permissions | needs 32 MB |
| FAT32 | larger disks | needs at least 65,525 clusters; no users or permissions |
| FAT12 | very small or old disks | no users or permissions |

How the disk is laid out is in [ARCHITECTURE.md](ARCHITECTURE.md#the-disk), and ext4 in [EXT4.md](EXT4.md).

## What works on real hardware

The target is the Geo GeoBook 2e (Celeron N3450, 4 GB of memory, 64 GB eMMC, 1366x768). "In QEMU" means tested there and
not yet on a real computer.

| Part | State |
|------|-------|
| UEFI start, the screen's own resolution | in QEMU |
| eMMC, NVMe and SATA (AHCI) storage | in QEMU |
| USB keyboard, mouse, sticks and hubs | in QEMU, with a USB 3 (xHCI) controller |
| Switching off and restarting | in QEMU, with what the firmware says (ACPI) |
| Built-in keyboard | only if it is connected as PS/2 |
| Sound | only HD Audio; many small laptops have I2S, which has no driver |
| Network | NE2000 and virtio cards only. These are in virtual machines, so a real computer has no network yet |
| Touchpad on I2C, Wi-Fi, Bluetooth, battery level, sleep | no drivers. Use a USB mouse |

`lspci` shows which driver has each device; `-` means none.
