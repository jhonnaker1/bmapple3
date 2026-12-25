# BMApple3

BMApple3 is a bare metal Apple III emulator for the Raspberry Pi. It runs
directly on the hardware, with no Linux underneath, the same way
[BMC64](https://github.com/randyrossi/bmc64) does for the Commodore 64,
[BMA800XL](https://github.com/aminch/bma800xl) for the Atari 800XL,
[BMCoco](https://github.com/jhonnaker1/bmcoco) for the Tandy Color Computer,
[BMApple2](https://github.com/jhonnaker1/bmapple2) for the Apple II,
[BMAtariST](https://github.com/jhonnaker1/bmatarist) for the Atari ST,
[BMTI994A](https://github.com/jhonnaker1/bmti994a) for the TI-99/4A and
[BMTRS80](https://github.com/jhonnaker1/bmtrs80) for the TRS-80.

There is no standalone open source Apple III emulator to build on, so
BMApple3 has its own core: [MAME](https://www.mamedev.org/)'s Apple ///
driver (by Nathan Woods and R. Belmont, BSD 3-Clause) ported onto the 6502
and floppy disk code of Jawaid Bazyar's
[GSSquared](https://github.com/jawaidbazyar2/gssquared) (GPL 3). MAME is
the reference: BMApple3's screens are checked against MAME's, pixel for
pixel.

BMApple3 is based on BMTRS80, which is based on BMTI994A, BMAtariST,
BMApple2 and BMCoco, which is based on
[BMA800XL](https://github.com/aminch/bma800xl) by Adam Minchinton, which is
based on [BMC64](https://github.com/randyrossi/bmc64) by Randy Rossi. The
kernel, display, sound, network and web UI come from those projects.

BMApple3 wouldn't be possible without the work behind the open source
projects it builds on. Thanks to their authors and contributors for making
it available; see the [third-party](docs/THIRD_PARTY.md) acknowledgements.

- Emulates the **Apple III** with 128, 256 or 512K: its banked memory, the
  6502's extended addressing, the two 6522s, the 6551 serial port, the
  clock, the keyboard, the bell and the 6-bit sound DAC
- All six video modes: 40 and 80 column text, and the 280, 560 and 140 dot
  graphics, in colour or on a green, amber or white monitor
- The built-in drive (.D1) and three external ones (.D2 to .D4): 140K
  images (`.dsk`, `.do`, `.po`, `.nib`) and bit-stream images (`.woz`),
  written back when the drive stops
- Cards for the four slots: the CFFA 2.0 CompactFlash card (two hard
  disks: raw images or MAME's `.chd`), the ThunderClock Plus and PCPI's
  Applicard (CP/M on a Z80); and, tried only in the PC simulator so far,
  the rest of MAME's: the Focus Drive and CMS SCSI II hard disk cards, the
  Titan /// Plus II, Microsoft's SoftCard ///, the Mockingboard, the Apple II
  Mouse Card and the Grafex-32 graphics card (F10)
- Saved states: ten slots in the menu
- Profiles: several Apple IIIs, each with its own memory, cards and disks
- Screen captures (Shift+F12), as PNG files on the card
- The serial port: to a file, to a TCP server, or waiting for one (ADTPro)
- Disks on the SD card or on up to three USB sticks (FAT32 or exFAT)
- USB keyboards, with ALPHA LOCK and the two Apple keys; USB gamepads or
  joysticks wired to the GPIO header as the Apple III's joystick
- No shutdown needed: just switch it off
- A menu (F12): disks, hard disks, saved states, slots, memory, the serial port, the
  joystick, the monitor's colour, video, sound and network
- Optional Ethernet or Wi-Fi with BMC64's web UI: manage the SD card from a
  browser, start disks, and change disks while the Apple III runs
- Updates itself from a release zip, keeping your files

## The Apple III's ROMs

The Apple III starts from Apple's 4K boot ROM, which is copyrighted and not
included. Copy `apple3.rom` (from MAME's `apple3.zip`) into the card's
`roms` folder. The cards have ROMs of their own, which go there too; see
[docs/ROMS.txt](docs/ROMS.txt).

## Disks

SOS and the Apple III's software are Apple's and others', so there are no
disks on the card: copy your disk images into its `disks` folder. Many are
on [apple3.org](https://www.apple3.org/) and in the
[Asimov archive](https://mirrors.apple2.org.za/ftp.apple.asimov.net/images/apple3/).

## Supported hardware

Every Pi the family runs on: the **Raspberry Pi 5, Pi 500 and Pi 500+**
(`kernel_2712.img`, 64-bit), the **Raspberry Pi 4 Model B and Pi 400**
(`kernel8-rpi4.img`, 64-bit), the **Raspberry Pi 3 Model B, B+ and A+ and
the Pi Zero 2 W** (`kernel8-32.img`), the **Pi 2 Model B** (`kernel7.img`)
and the **Pi Zero and Zero W** (`kernel.img`). It has been run on a Pi 5
and (0.2.0) a Pi 4, at full speed; the other boards haven't been tried yet. The menu shows the
speed, as a percentage of the real machine's. On the Pi 4 and 5 the
display runs at 60 Hz, and the CRT effect and smooth scaling are drawn by
the 3D GPU. See [docs/PI4.md](docs/PI4.md) and [docs/PI5.md](docs/PI5.md).

## Getting started

1. Format an SD card as FAT32.
2. Copy the contents of a release zip (or of `build/sdcard/` after building)
   to the root of the card.
3. Copy `apple3.rom` to the card's `roms` folder, and your disk images to
   `disks`.
4. Boot the Pi with a USB keyboard connected. Press **F12** for the menu:
   *Disks* puts a disk in a drive, and *Start from the Disk in .D1* starts
   SOS from it.

## Keys

| Key            | On the Apple III                                        |
|----------------|---------------------------------------------------------|
| F12            | BMApple3's menu (Shift+F12 saves a screen capture)      |
| F11            | RESET; Ctrl+F11 is CTRL-RESET                           |
| Caps Lock      | ALPHA LOCK (a locking key, on to start with)            |
| Left Alt       | Open Apple                                              |
| Right Alt      | Solid Apple                                             |
| Arrow keys, Escape, Tab, Return | The Apple III's                        |
| Numeric keypad | The Apple III's numeric keypad                          |

Gamepads are the joystick: the left stick or D-pad moves, **A** and **B**
are its two buttons. **Home**, or **Select+Start** together, opens the
menu, where the D-pad moves, **A** chooses and **B** goes back.

See the [User Guide](docs/USER_GUIDE.md) for all the details, including the
options in `cmdline.txt` and the GPIO joystick wiring. All the documents are
listed in [docs/README.md](docs/README.md).

## Building

```
./build_sdcard.sh
```

builds everything (the kernels for all the boards; `./build_sdcard.sh pi5`
builds one) and stages the SD card files in `build/sdcard/`. It works on
Linux and macOS. See [docs/BUILDING.md](docs/BUILDING.md).

BMApple3 can also run on a PC, in a simulator, for testing and debugging
(with gdb, lldb or strace), and live in a web page: see
[docs/SIMULATOR.md](docs/SIMULATOR.md).

## On macOS, Windows and Linux

The same emulator also runs as a desktop app, on [SDL 3](https://libsdl.org/)
(`src/desktop`). It is a work in progress: it is built by CI for macOS
(Apple silicon and Intel), Windows x64 and Linux x64, but so far has only
been used on a Mac (and the Windows build under Wine). The first time it
starts it asks for MAME's `apple3.zip`; its "SD card" is the `BMApple3`
folder in Documents. See [src/desktop/README.txt](src/desktop/README.txt).

```
cmake -S src/desktop -B build-desktop -DCMAKE_BUILD_TYPE=Release
cmake --build build-desktop
```

needs SDL 3 installed (`brew install sdl3`), or add
`-DBMAPPLE3_VENDORED_SDL=ON` to build it in.

## How it fits together

```
src/main.cpp, kernel.cpp   Circle kernel: USB, GPIO, SD card; runs the emulator on core 1
src/fbl.cpp                Display (dispmanx layer, optional CRT shader), from BMC64
src/vchiqsound*.cpp        Sound over HDMI or the headphone jack, from BMC64
src/network.cpp, webui/    Ethernet / Wi-Fi and the web UI, from BMC64
src/host.h                 What the kernel offers the emulator
src/apple3/                The Apple III core: MAME's Apple /// driver on GSSquared's 6502
src/apple3/a3core.h        The core's C interface
src/port/platform.c        The front end: the ROMs, disks, cards, settings, pacing
src/port/screen.c          The Apple III's screen to the display, the monitor's colour
src/port/audio.c           The sound output
src/port/input.c           Keyboard, gamepads and GPIO joysticks into the Apple III
src/port/serial.c          The serial port: a file, TCP
src/port/menu.c, osd.c     The menu
src/port/profiles.c, media.c  Profiles; the drives and what is in them
src/port/screen_capture.c  Screen captures
src/port/videomode.c       The display's mode (video.txt)
src/update/                The updater, from BMC64
src/port/usbsticks.c       USB sticks in the menu's file browser (with fswrap.c)
third_party/gssquared      GSSquared's 6502 and floppy disk code (vendored)
third_party/z80            superzazu's Z80 emulator, for the Applicard (vendored)
third_party/zlib           zlib (submodule)
third_party/circle-stdlib  Circle and newlib (submodule)
src/av/, src/v3d/, src/kms Shared Pi 4/5 video, GPU and display drivers
tools/hostsim              Runs the emulator port on a PC for testing
tools/a3run                Runs the core alone on a PC, for development
```

## Contributors

- [Jawaid Bazyar](https://github.com/jawaidbazyar2):
  [GSSquared](https://github.com/jawaidbazyar2/gssquared), whose 6502 and
  floppy disk code (the Disk III's logic state sequencer and its .dsk, .po
  and .woz images) run BMApple3's Apple III.

## Licence

BMApple3 is free software under the GNU General Public License version 3;
see [LICENSE](LICENSE). It includes software from other projects under
their own licences (MAME's Apple /// driver under the BSD 3-Clause licence,
GSSquared under the GPL version 3, superzazu's Z80 under the MIT licence);
see [docs/THIRD_PARTY.md](docs/THIRD_PARTY.md).
