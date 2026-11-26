# BMTI994A

BMTI994A is a bare metal TI-99/4A emulator for the Raspberry Pi. It runs
the [TI-99/Sim](https://www.mrousseau.org/programs/ti99sim/) emulator by
Marc Rousseau directly on the hardware, with no Linux underneath, the same
way [BMC64](https://github.com/randyrossi/bmc64) does for the Commodore 64,
[BMA800XL](https://github.com/aminch/bma800xl) for the Atari 800XL,
[BMCoco](https://github.com/jhonnaker1/bmcoco) for the Tandy Color Computer,
[BMApple2](https://github.com/jhonnaker1/bmapple2) for the Apple II and
[BMAtariST](https://github.com/jhonnaker1/bmatarist) for the Atari ST.

BMTI994A is based on BMAtariST, which is based on BMApple2, which is based
on BMCoco, which is based on [BMA800XL](https://github.com/aminch/bma800xl)
by Adam Minchinton, which is based on
[BMC64](https://github.com/randyrossi/bmc64) by Randy Rossi. The emulator is
replaced by TI-99/Sim; the kernel, display, sound, network and web UI come
from those projects.

BMTI994A wouldn't be possible without the work behind the open source
projects it builds on. Thanks to their authors and contributors for making
it available; see the [third-party](docs/THIRD_PARTY.md) acknowledgements.

- Emulates the TI-99/4A with TI-99/Sim's TMS9900 CPU, TMS9918A video,
  TMS9901, TMS9919 sound chip and TMS5220 speech synthesizer: an American
  TI (59.94 Hz) or a European one (50 Hz)
- Cartridges: TI-99/Sim's `.ctg` files, or the ROM files other emulators
  use (`name-C.bin`, with `name-G.bin` and `name-D.bin`, and the `-8`/`-9`
  bank switched ones), made into `.ctg` files on the card when first used
- The Disk Controller with three drives, DSK1 to DSK3 (`.dsk` V9T9 and
  PC99 images, `.hfe`), written back to the card two seconds after the TI
  has used them
- Cartridges and disks on the SD card or on up to three USB sticks
- The Speech Synthesizer, mixed in with the sound chip, both made in step
  with the CPU
- Frames locked to the display's refresh for perfectly smooth scrolling
  (the Pi 4 and 5 switch the display to the TI's 59.94 or 50 Hz), with the
  sound kept in step
- USB keyboards with the TI's Fctn (Alt), Ctrl and Alpha Lock (Caps Lock),
  PC symbols typed the TI's way; USB gamepads, joysticks wired to the GPIO
  header or the arrow keys as the TI's two joysticks
- Saved states: four slots, the whole machine
- No shutdown needed: just switch it off
- A menu (F12) in the style of the TI's screens, for everything: the
  cartridge, disks, saved states, the console ROM, TV standard, speech,
  joysticks, colours, video, sound and network
- Optional Ethernet or Wi-Fi with BMC64's web UI: manage the SD card from a
  browser and start cartridges and disks

## The TI's ROMs

Texas Instruments' ROMs are copyrighted and not included. Copy your own
into the card's `roms` folder: MAME's `ti99_4a` set (needed), and, if you
want them, `ti99_fdc` (the Disk Controller) and `ti99_speech` (the Speech
Synthesizer), unzipped, or the older `994arom.bin`, `994agrom.bin`,
`disk.bin` and `spchrom.bin`, or TI-99/Sim's `.ctg` files. BMTI994A makes
what TI-99/Sim needs from them when it starts. See
[docs/ROMS.txt](docs/ROMS.txt).

## Supported hardware

Every Pi the family runs on: the **Raspberry Pi 4 Model B and Pi 400**
(`kernel8-rpi4.img`, 64-bit), the **Raspberry Pi 5, Pi 500 and Pi 500+**
(`kernel_2712.img`, 64-bit), the **Raspberry Pi 3 Model B, B+ and A+ and
the Pi Zero 2 W** (`kernel8-32.img`), the **Pi 2 Model B** (`kernel7.img`)
and the **Pi Zero and Zero W** (`kernel.img`). The TI's 3 MHz TMS9900 is
light work (on a Mac, TI-99/Sim runs it at more than a hundred times its
real speed). It has been run on a Pi 5; the other Pis haven't been tried
yet, and how fast each runs it hasn't been measured: the menu shows the
speed, as a percentage of the real machine's. On the Pi 4
and 5 the display runs at the TI's exact refresh rate, and the CRT effect
and smooth scaling are drawn by the 3D GPU. See [docs/PI4.md](docs/PI4.md)
and [docs/PI5.md](docs/PI5.md).

## Getting started

1. Format an SD card as FAT32.
2. Copy the contents of a release zip (or of `build/sdcard/` after building)
   to the root of the card.
3. Copy the TI's ROMs to the card's `roms` folder (see above), cartridges
   to `cartridges` and disk images to `disks`.
4. Boot the Pi with a USB keyboard connected. The TI's title screen comes
   up: press a key, then 1 for TI BASIC. Press **F12**, choose
   *Cartridge*, *Insert a Cartridge...*, and choose one: the TI starts
   again with it.

## Keys

| Key                      | On the TI                                         |
|--------------------------|---------------------------------------------------|
| F12                      | BMTI994A's menu                                   |
| Alt (or Windows/Command) | Fctn                                              |
| Ctrl                     | Ctrl                                              |
| Caps Lock                | Alpha Lock (stays down until pressed again)       |
| Arrow keys               | Fctn E, S, D, X: the cursor                       |
| Backspace                | Fctn S (back a character)                         |
| Delete, Insert           | Fctn 1 (DEL), Fctn 2 (INS)                        |
| F1 to F9                 | Fctn 1 to Fctn 9 (Fctn 4 is CLEAR, the break key) |
| F10                      | Fctn = (QUIT)                                     |
| Esc                      | Fctn 9 (BACK)                                     |
| Tab                      | Fctn 7 (AID)                                      |
| Symbols (" ' [ ] ? ...)  | typed the TI's way (Fctn P, Fctn O, Fctn R...)    |

Gamepads are the joysticks: the left stick or D-pad moves, **A** or **B**
fires, **X** types Space, **Y** and **Start** Enter, and the shoulder
buttons 1 and 2. **Home**, or **Select+Start** together, opens the menu,
where the D-pad moves, **A** chooses and **B** goes back.

See the [User Guide](docs/USER_GUIDE.md) for all the details, including the
options in `cmdline.txt` and the GPIO joystick wiring. All the documents are
listed in [docs/README.md](docs/README.md).

## Building

```
./build_sdcard.sh
```

builds everything (the kernels for all the boards; `./build_sdcard.sh pi4`
builds one) and stages the SD card files in `build/sdcard/`. It works on
Linux and macOS. See [docs/BUILDING.md](docs/BUILDING.md).

BMTI994A can also run on a PC, in a simulator, for testing and debugging
(with gdb, lldb or strace), and live in a web page: see
[docs/SIMULATOR.md](docs/SIMULATOR.md).

## How it fits together

```
src/main.cpp, kernel.cpp   Circle kernel: USB, GPIO, SD card; runs the TI on core 1
src/fbl.cpp                Display (dispmanx layer, optional CRT shader), from BMC64
src/vchiqsound*.cpp        Sound over HDMI or the headphone jack, from BMC64
src/network.cpp, webui/    Ethernet / Wi-Fi and the web UI, from BMC64
src/host.h                 What the kernel offers the emulator
src/port/platform.c        The front end: starting the TI, settings, the main loop
src/port/machine.cpp       TI-99/Sim's TI, run a frame at a time, and its sound
src/port/vdp_render.cpp    The TMS9918A's picture, drawn each frame
src/port/screen.c          The picture and its border to the display
src/port/audio.c           The sound output
src/port/keymap.cpp        USB keys to the TI's keyboard
src/port/input.c           Keyboard, gamepads and GPIO joysticks into the TI
src/port/roms.c            The ROMs on the card
src/port/roms_make.cpp     TI-99/Sim's .ctg files made from ROM dumps
src/port/ti_support.cpp    TI-99/Sim's file finding, for the SD card
src/port/statusbar.c       The disk activity light
src/port/menu.c, osd.c     The menu, drawn in a TI-style font
src/port/usbsticks.c       USB sticks in the menu's file browser (with fswrap.c)
src/port/ti99sim.mk        TI-99/Sim's source list
third_party/ti99sim        TI-99/Sim (submodule)
third_party/circle-stdlib  Circle and newlib (submodule)
src/av/, src/v3d/, src/kms Shared Pi 4/5 video, GPU and display drivers
tools/hostsim              Runs the emulator port on a PC for testing
```

TI-99/Sim is used unmodified: everything specific to BMTI994A is in `src/`.

## Licence

BMTI994A is free software under the GNU General Public License version 3;
see [LICENSE](LICENSE). It includes software from other projects under
their own licences (TI-99/Sim under the GPL version 2 or later); see
[docs/THIRD_PARTY.md](docs/THIRD_PARTY.md).
