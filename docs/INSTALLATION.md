# Installation

## What you need

- A Raspberry Pi: a Pi 5, Pi 500 or Pi 500+, a Pi 4 Model B or Pi 400, a
  Pi 3 Model B, B+ or A+, a Pi Zero 2 W, a Pi 2 Model B, or a Pi Zero or
  Zero W (how fast each runs the TI hasn't been measured yet; see the User
  Guide)
- A microSD card (BMTI994A itself needs only a few MB; cartridges and disk
  images are tiny)
- An HDMI display, ideally one that accepts 720p at 60 Hz (and 50 Hz, for
  a European TI)
- A USB keyboard; a USB gamepad if you like
- The TI-99/4A's ROMs (see below)

## Prepare the SD card

1. Download `bmti994a-v<version>.zip` from the releases page, or build it
   yourself (see [BUILDING.md](BUILDING.md)) and use `build/sdcard/`.
2. Format the SD card as FAT32.
3. Extract the zip to the root of the card, so that the kernels
   (`kernel_2712.img`, `kernel8-rpi4.img`, `kernel8-32.img`, `kernel7.img`,
   `kernel.img`) and `config.txt` are at the top level, not in a folder (a
   Pi 4 or 5 with them in a folder shows its firmware's "not found" screen).
4. Copy the TI's ROMs into the `roms` folder (below), your cartridges into
   `cartridges` and disk images into `disks`.
5. Put the card in the Pi, connect the display and keyboard, and switch on.

There is no image to write and nothing to install on the card beyond
copying the files.

## The TI's ROMs

The TI-99/4A's ROMs are Texas Instruments', and copyrighted, so BMTI994A
can't include them. Copy yours into the `roms` folder: MAME's `ti99_4a`
set (unzipped: `994a_rom_hb.u610`, `994a_rom_lb.u611`, `994a_grom0.u500` to
`994a_grom2.u502`) for the console, and if you want them `ti99_fdc` for the
Disk Controller and `ti99_speech` for the Speech Synthesizer. Older names
(`994arom.bin`, `994agrom.bin`, `disk.bin`, `spchrom.bin`) and TI-99/Sim's
`.ctg` files work too. See [ROMS.txt](ROMS.txt).

## First boot

BMTI994A makes TI-99/Sim's ROM files from your dumps (the first time only),
and the TI's title screen comes up a few seconds after switching on. Press
a key, then **1** for TI BASIC. Press **F12** for the menu: *Cartridge*,
*Insert a Cartridge...* puts a cartridge in, and the TI starts again with
it. The cartridge and disks are remembered for next time.

USB keyboards and gamepads can be plugged in and out while it runs.

The display is set to 720p at 60 Hz. If you get no picture, see
[Troubleshooting](USER_GUIDE.md#troubleshooting) in the User Guide.

## Networking (optional)

To manage the card's files from a browser (and copy the ROMs to it), and
start cartridges and disks from it,
turn on Ethernet or Wi-Fi under *Network* in the F12 menu, then reboot; the
web UI's address is shown at the bottom of the screen. For Wi-Fi, *Scan
for Wi-Fi Networks* lists the networks in range and asks for the password.
See [Networking and the web UI](USER_GUIDE.md#networking-and-the-web-ui).

## Upgrading

Copy the new release's files over the old ones, except for files you have
changed: `config.txt` and `cmdline.txt` if you edited them. Your settings
(`bmti994a.cfg`, `wpa_supplicant.conf`), your ROMs, cartridges, disk images
and saved states are not in the release zip and stay as they are.

With networking on, a new kernel (`kernel_2712.img` for a Pi 5, 500 or
500+, `kernel8-rpi4.img` for a Pi 4 or 400, `kernel8-32.img` for a Pi 3 or
Zero 2 W, `kernel7.img` for a Pi 2, `kernel.img` for a Pi Zero or Zero W)
can also be uploaded in the web UI's file manager and started with
**Reboot**. Updates that change other files (the Pi firmware in the root or
in `firmware/`) need the card in a computer.
