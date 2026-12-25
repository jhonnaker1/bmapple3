# Installation

## What you need

- A Raspberry Pi: a Pi 5, Pi 500 or Pi 500+, a Pi 4 Model B or Pi 400, a
  Pi 3 Model B, B+ or A+, a Pi Zero 2 W, a Pi 2 Model B, or a Pi Zero or
  Zero W (it has been run on a Pi 5; the others haven't been tried yet)
- A microSD card (BMApple3 itself needs only a few MB; disk images are
  140K each)
- An HDMI display, ideally one that accepts 720p at 60 Hz
- A USB keyboard; a USB gamepad if you like
- The Apple III's boot ROM, `apple3.rom`, from MAME's `apple3.zip` (see
  below)
- Disk images: a SOS boot disk at least (Business BASIC, the System
  Utilities, a game)

## Prepare the SD card

1. Download `bmapple3-v<version>.zip` from the releases page, or build it
   yourself (see [BUILDING.md](BUILDING.md)) and use `build/sdcard/`.
2. Format the SD card as FAT32.
3. Extract the zip to the root of the card, so that the kernels
   (`kernel_2712.img`, `kernel8-rpi4.img`, `kernel8-32.img`, `kernel7.img`,
   `kernel.img`) and `config.txt` are at the top level, not in a folder (a
   Pi 4 or 5 with them in a folder shows its firmware's "not found" screen).
4. Copy `apple3.rom` into the `roms` folder, and your disk images into
   `disks`.
5. Put the card in the Pi, connect the display and keyboard, and switch on.

There is no image to write and nothing to install on the card beyond
copying the files.

BMApple3 also works from a [BMBoot](https://github.com/jhonnaker1/bmboot)
card, which holds several of the BM emulators, each in its own folder.

## The ROMs

The Apple III starts from Apple's 4K boot ROM, which is copyrighted, so
BMApple3 can't include it. Unzip `apple3.rom` from MAME's `apple3.zip`
into the `roms` folder. The cards for the slots (the CFFA 2.0 CompactFlash
card, the ThunderClock Plus and the Applicard) need their ROMs there too,
from MAME's sets: see [ROMS.txt](ROMS.txt).

## Disks

SOS and Apple III software aren't on the card. Disk images are on
[apple3.org](https://www.apple3.org/) and in the
[Asimov archive](https://mirrors.apple2.org.za/ftp.apple.asimov.net/images/apple3/):
140K images (`.dsk`, `.do`, `.po`, `.nib`) or `.woz`. Business BASIC or
the System Utilities make a good first disk.

## First boot

The Apple III starts from the disk in its built-in drive, .D1. The first
time there is none, so it says RETRY. Press **F12** for the menu: *Disks*,
*.D1*, *Insert a Disk...* and choose one, then *Start from the Disk in
.D1*. The disk stays in .D1 for next time.

USB keyboards and gamepads can be plugged in and out while it runs.

The display is set to 720p at 60 Hz. If you get no picture, see
[Troubleshooting](USER_GUIDE.md#troubleshooting) in the User Guide.

## Networking (optional)

To manage the card's files from a browser (and copy the ROM and disks to
it), and start disks from it, turn on Ethernet or Wi-Fi under *Network* in
the F12 menu, then reboot; the web UI's address is shown at the bottom of
the screen. For Wi-Fi, *Scan for Wi-Fi Networks* lists the networks in
range and asks for the password. See
[Networking and the web UI](USER_GUIDE.md#networking-and-the-web-ui).

## Upgrading

A BMApple3 with the updater (0.3.0 or later) installs a release zip itself,
from the web UI's Update page or copied to the card as
`bmapple3-update.zip`. It asks before it replaces anything, keeps the files
you changed and backs up the rest: see [UPDATER.md](UPDATER.md).

By hand, or from 0.2.0 or earlier: copy the new release's files over the
old ones, except for files you have
changed: `config.txt` and `cmdline.txt` if you edited them. Your settings
(`bmapple3.cfg`, `wpa_supplicant.conf`), your profiles, ROMs, disk images
and saved states are not in the release zip and stay as they are.

With networking on, a new kernel (`kernel_2712.img` for a Pi 5, 500 or
500+, `kernel8-rpi4.img` for a Pi 4 or 400, `kernel8-32.img` for a Pi 3 or
Zero 2 W, `kernel7.img` for a Pi 2, `kernel.img` for a Pi Zero or Zero W)
can also be uploaded in the web UI's file manager and started with
**Reboot**. Updates that change other files (the Pi firmware in the root or
in `firmware/`) need the card in a computer.
