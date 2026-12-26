#!/usr/bin/env python3
"""What belongs to the computer itself, under QEMU: switching off and restarting, and what lspci says, and sound.

Needs what qemu_files.py needs.
Usage: python tools/tests/qemu_hardware.py [part]        all parts at once without one
"""
import array, math, os, shutil, struct, subprocess, sys, time

import qemu_aode, qemu_files
from aode.screen import BAR, Desktop

ROOT = qemu_files.ROOT
OUT = os.path.join(ROOT, "build", "qemu-hardware")
PORT = 5861                                    # and the next ones, one for each part

def start(here, args):
    q = Desktop(["-drive", "file=%s,format=raw,index=0,media=disk" % os.path.join(here, "ao-os.iso")] + args)
    q.dir = here
    return q

def off(q, seconds=15):
    try: return q.p.wait(seconds) == 0
    except subprocess.TimeoutExpired: return False

def power(here):
    """Two chipsets, whose registers for it are at different places."""
    failed = 0
    for machine in ("pc", "q35"):
        q = start(here, ["-machine", machine])
        try:
            q.wait_boot()
            q.type("reboot\n"); time.sleep(4); q.wait_boot()
            q.say("echo back", "\nback")
            q.type("shutdown\n")
            q.check("%s: it switches off" % machine, off(q))
            failed += q.failed
        finally: q.close()
    return failed

def devices(here):
    """Each driver gets its device; one that is broken goes to nobody."""
    q = start(here, ["-machine", "q35", "-nic", "none", "-device", "qemu-xhci", "-device", "sdhci-pci", "-device", "virtio-net-pci,addr=9", "-device", "ne2k_pci,addr=a", "-device", "virtio-rng-pci",
                     "-drive", "if=none,id=n,format=raw,file=" + os.path.join(here, "nvme.img"), "-device", "nvme,serial=1,drive=n"])
    try:
        q.wait_boot(); q.type("clear\n"); q.type("lspci\n")
        q.check("lspci", q.wait_for("USB", 5)); time.sleep(0.5)
        have = {l[18:38].strip(): l[38:] for l in q.screen().splitlines() if l[2:3] == ":"}
        nets = sorted(l[38:] for l in q.screen().splitlines() if l[18:26] == "Ethernet")
        for kind, driver in (("USB", "xhci"), ("NVMe drive", "nvme"), ("SD or eMMC", "-"), ("Graphics", "-"), ("SATA disks", "-")): q.check("%s: %s" % (kind, driver), have.get(kind) == driver)
        q.check("one of two network cards is used", nets == ["-", "virtio-net"])
    finally: q.close()
    return q.failed

def wav(rate, channels, hz, seconds):
    frames = array.array("h", [int(12000 * math.sin(2 * math.pi * hz * i / rate)) for i in range(int(rate * seconds)) for _ in range(channels)]).tobytes()
    return b"RIFF" + struct.pack("<I", 36 + len(frames)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, channels, rate, rate * channels * 2, channels * 2, 16) + b"data" + struct.pack("<I", len(frames)) + frames

def pieces(path):
    """What was played: (seconds, tone, loudest) of each piece between silences."""
    data = open(path, "rb").read()
    rate, left = struct.unpack_from("<I", data, 24)[0], array.array("h", data[44:len(data) - len(data) % 4])[::2]
    found, began, last = [], None, 0
    for i, s in enumerate(list(left) + [0] * rate):
        if abs(s) > 100:
            if began is None: began = i
            last = i
        elif began is not None and i - last > rate // 20:
            part = left[began:last + 1]
            found.append((len(part) / rate, sum(a < 0 <= b for a, b in zip(part, part[1:])) * rate / max(1, len(part)), max(part)))
            began = None
    return found

def sound(here, controller="intel-hda", disk="if=ide,index=1", more=[], folder="/"):
    """A file and a beep, as they come out of the computer."""
    out, img = os.path.join(here, controller + ".wav"), os.path.join(here, "user.img")
    qemu_files.make_disk(img, {"LONG    WAV": wav(44100, 2, 440, 3), "LOW     WAV": wav(8000, 1, 300, 1), "BAD     WAV": b"RIFF????WAVE", "TONE    AOB": qemu_files.program("tone")})
    q = start(here, ["-drive", "file=%s,format=raw,%s" % (img, disk), "-audiodev", "wav,id=s,path=" + out, ] + more + ["-device", controller, "-device", "hda-output,audiodev=s"])
    try:
        q.wait_boot(); q.type("cd %s\n" % folder)
        q.say("volume", "Volume: 70%"); q.say("volume 100", "Volume: 100%"); q.say("volume 101", "Usage")
        q.say("play bad.wav", "not a .wav file")
        q.say("play long.wav low.wav", "8000 Hz, 16 bits, mono"); time.sleep(3)
        q.check("the length is right", "0:03, 44100 Hz, 16 bits, stereo" in q.screen())
        q.type("clear\n"); q.type("tone.aob\n"); q.check("a program beeps, and plays with others", q.wait_for("tone done", 20)); time.sleep(1)
    finally: q.close()
    heard = pieces(out)
    print("     " + ", ".join("%.2f s of %d Hz up to %d" % h for h in heard))
    near = lambda h, seconds, hz, loud: abs(h[0] - seconds) < 0.02 and abs(h[1] - hz) < hz / 50 and abs(h[2] - loud) < loud / 20
    q.check("everything was heard once", len(heard) == 3)
    if len(heard) == 3:
        q.check("the files, one after the other without a gap", abs(heard[0][0] - 4) < 0.02 and abs(heard[0][1] - 405) < 10 and abs(heard[0][2] - 12000) < 600)
        q.check("the beep", near(heard[1], 0.5, 1000, 8000))
        q.check("two programs together", abs(heard[2][0] - 1) < 0.15 and abs(heard[2][2] - 16000) < 800)
    return q.failed

def sound_newer(here):
    """The controller of newer chipsets, behind an IOMMU."""
    return sound(here, "ich9-intel-hda", "if=none,id=u", ["-machine", "q35", "-device", "intel-iommu", "-device", "qemu-xhci", "-device", "usb-storage,drive=u"], "/usb")

def volume(here):
    """The keys for it, also of a USB keyboard, and the sign on the desktop's bar."""
    out, img = os.path.join(here, "out.wav"), os.path.join(here, "user.img")
    qemu_files.make_disk(img, {"SONG    WAV": wav(48000, 1, 500, 1)})
    q = start(here, ["-drive", "file=%s,format=raw,if=ide,index=1" % img, "-audiodev", "wav,id=s,path=" + out, "-device", "ich9-intel-hda", "-device", "hda-micro,audiodev=s", "-device", "qemu-xhci"])
    try:
        q.wait_boot()
        q.key("volumeup"); q.say("volume", "Volume: 75%"); q.key("volumedown"); q.key("volumedown"); q.say("volume", "Volume: 65%")
        q.key("audiomute"); q.say("volume", "Volume: 0%"); q.key("audiomute"); q.say("volume", "Volume: 65%")
        q.cmd("device_add usb-kbd,id=k"); time.sleep(2)             # it gets the keys now
        q.key("volumeup"); q.say("volume", "Volume: 70%"); q.key("audiomute"); q.say("volume", "Volume: 0%"); q.key("volumeup")
        q.type("aode\n"); time.sleep(2)
        q.click(908, BAR + 20); q.click(1014, BAR - 20); q.shot("sign"); q.check("a click on the line sets it", q.at(1000, BAR - 21) == (0x6C, 0xA8, 0xFF))
        q.say("volume", "Volume: 100%")
        q.key("meta_l"); time.sleep(1); q.type("song"); time.sleep(1); q.key("ret"); time.sleep(4)
        q.shot("played")
    finally: q.close()
    heard = pieces(out)
    print("     " + ", ".join("%.2f s of %d Hz up to %d" % h for h in heard))
    q.check("the menu finds a sound file and plays it", len(heard) == 1 and abs(heard[0][0] - 1) < 0.02 and abs(heard[0][1] - 500) < 5 and heard[0][2] > 11500)
    return q.failed

PARTS = [power, devices, sound, sound_newer, volume]

def run(part):
    here = os.path.join(OUT, part.__name__)
    os.makedirs(here, exist_ok=True)
    open(os.path.join(here, "nvme.img"), "wb").write(bytes(4 << 20))
    qemu_files.SYMS.update(qemu_files.kernel_symbols())
    shutil.copy(os.path.join(ROOT, "ao-os.iso"), here)
    qemu_files.PORT = PORT + PARTS.index(part)
    return 1 if part(here) else 0

if __name__ == "__main__":
    sys.exit(qemu_aode.main(PARTS, run, __file__))
