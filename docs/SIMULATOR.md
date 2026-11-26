# Testing and debugging BMTI994A on a PC

BMTI994A isn't tested in QEMU. On the Pi it runs bare metal, on the Circle
kernel with no Linux underneath, and QEMU's Raspberry Pi machines don't
emulate enough of the Pi (its VideoCore display, HDMI sound, USB and Wi-Fi
as BMTI994A uses them) to run it. There would be nothing to strace either:
strace follows a Linux program's system calls, and BMTI994A makes none.

What BMTI994A has instead is a **PC simulator** (`tools/hostsim`, from
BMCoco): the same emulator code that runs on the Pi (TI-99/Sim and
BMTI994A's front end for it, `src/port/`), built as an ordinary program for
Linux or macOS, with a simulated display, sound, keyboard, joysticks and SD
card in place of the Pi's. Because it's an ordinary program, **gdb, lldb,
strace and the rest work on it** as on any other program.

## What it can and can't show

The simulator runs the TI's emulation, its ROMs, the menu, the ROM files
made from dumps, cartridges, the disk handling, saved states, and
BMTI994A's pacing and sound logic. A
problem in any of those usually shows up in it too.

It does **not** run the Pi side: the Circle kernel, the Pi's display and
sound drivers, USB, Wi-Fi and Circle's network stack, and the SD card
driver. And a PC is much faster than a Pi: the simulator says nothing about
whether a Pi keeps up (the menu's speed line, on the Pi, does).

So the simulator is the first place to look, and if a problem doesn't show
up there, the Pi's log (at the end of this page) is the next.

## Setting it up

You need a C and C++ compiler (C++20), `make`, `git`, `unzip` and
Python 3. No
Raspberry Pi toolchain is needed for the simulator.

**Linux** (Debian, Ubuntu, Raspberry Pi OS):

```
sudo apt install build-essential git curl unzip python3 gdb strace
```

**macOS**: install Xcode's command line tools (`xcode-select --install`),
which include `clang`, `make`, `git` and the `lldb` debugger.

Get the source, with TI-99/Sim (a git submodule):

```
git clone https://github.com/jhonnaker1/bmti994a
cd bmti994a
git submodule update --init third_party/ti99sim
```

(`git clone --recursive` works too, but also fetches circle-stdlib, which
only the Pi build needs.)

Build and run the tests:

```
tools/hostsim/run_tests.sh
```

Texas Instruments' ROMs can't be shipped, so the tests run a stand-in
console ROM (`tools/hostsim/make_test_rom.py`, a small TMS9900 program:
colour bars, and a red border and a 440 Hz tone while a key is down), made
into TI-994A.ctg as real ROM dumps are. They check the ROM files being
made, the frame lock (NTSC and PAL), the picture, the keyboard, the sound,
the menu, settings, joysticks, saved states, cartridges (made from a ROM
file), a card with no ROMs, and the web UI's requests.

With the TI's own ROMs, they also boot to the title screen and TI BASIC,
type a program that changes the screen's colour and plays a tone and run
it, check the speech ROM, and, with the Disk Controller's ROM, save a
program to a blank disk image, check it was written back to the card, and
load it back and run it in a new session. Give them a folder with MAME's
`ti99_4a.zip`, `ti99_speech.zip` and `ti99_fdc.zip` (or the files in them):

```
BMTI994A_ROMS=~/mame/roms tools/hostsim/run_tests.sh
```

Each test runs in its own folder under `tools/hostsim/out/`, which stands
in for the SD card, with its log (`log.txt`) and screenshots (`.ppm`).

## Using it live

```
tools/hostsim/live.sh
```

then open <http://127.0.0.1:8064/> in a browser. The TI's screen, sound,
keyboard and gamepads are in the page, and F12 opens BMTI994A's menu as on
the Pi. The simulator's SD card is `tools/hostsim/out/live`, set up as the
Pi's, with `roms`, `cartridges`, `disks` and `snapshots` folders. Give it a
folder with the TI's ROMs (MAME's `ti99_*.zip` sets are unzipped into
`roms`); without one it runs the tests' stand-in:

```
tools/hostsim/live.sh /path/to/your/mame/roms
```

Options from `cmdline.txt` go in `BMTI994A_CMDLINE`:

```
BMTI994A_CMDLINE="volume=50" tools/hostsim/live.sh
```

Its messages (the same as the Pi's log, TI-99/Sim's included) go to the
terminal. Ctrl+C stops it.

## Debugging it

### Where is it stuck? (gdb or lldb)

Start it live as above, get it into the state where it's stuck, and attach
a debugger to it from another terminal.

Linux:

```
sudo gdb -p $(pgrep -f build/bmti994a_sim)
(gdb) thread apply all bt
```

macOS:

```
lldb -p $(pgrep -f build/bmti994a_sim)
(lldb) thread backtrace all
```

The backtrace shows where each thread is, in BMTI994A's and TI-99/Sim's
source (the simulator is built with debugging information). When the
emulation is running normally, the main thread is somewhere under
`ti_run_frame()` (the TI's CPU, TI-99/Sim's `Run()`) or
`host_video_present()` (waiting for the next frame). Type `continue` to let it go on, or `detach` and `quit` to leave it
running.

To run it under the debugger from the start instead, run it from its SD
card folder:

```
cd tools/hostsim/out/live
BMTI994A_LIVE=8064 BMTI994A_CMDLINE="root=." gdb ../../build/bmti994a_sim
(gdb) run < /dev/null
```

and press Ctrl+C in gdb when it's stuck.

### Scripts

The simulator can also run a script of key presses, typing and
screenshots on its standard input, with time measured in frames, so that a
problem can be repeated exactly. For example:

```
cd tools/hostsim/out/live
printf '300 shot title.ppm\n310 key 0x45 1\n312 key 0x45 0\n340 shot menu.ppm\n341 quit\n' |
    BMTI994A_CMDLINE="root=." ../../build/bmti994a_sim
```

saves the title screen at frame 300, presses F12 (USB HID usage 0x45) and
saves the menu at frame 340. The commands are listed at the top of
`tools/hostsim/host_sim.c`, and `tools/hostsim/run_tests.sh` has many
examples.

Useful settings, as environment variables:

| Variable                        | Does                                                       |
|---------------------------------|------------------------------------------------------------|
| `BMTI994A_CMDLINE`             | Options as in `cmdline.txt` (`root=.` is the SD card)      |
| `BMTI994A_REFRESH`             | The display's refresh rate (default 60)                    |
| `BMTI994A_SIM_RATE`            | The sound output's rate (48000 for a Pi 4 or 5's HDMI)     |
| `BMTI994A_IP`                  | Pretend the network is up with this address (from frame 100) |
| `BMTI994A_WIFI`                | Pretend Wi-Fi is running, with a few networks to choose from |
| `BMTI994A_REFRESH_LATER`       | Change the display's refresh rate to this at frame 30      |
| `BMTI994A_USB`                 | USB sticks plugged in from the start (1 to 3): the folders `usb/`, `usb2/` and `usb3/`; the script's `usb` command plugs one in or pulls it out |
| `BMTI994A_SOUND_MIN_MS`         | The board's shortest sound buffer, as the Pi 4 (32) and 5 (40) have |

## On the Pi itself

On the Pi there is no debugger or strace, but there is a log. Add
`enable_logging=file` to the line in `cmdline.txt`, and BMTI994A writes
`bmti994a.log` in the root of the SD card (and to the serial port: GPIO14
TX and GPIO15 RX at 115200 baud, for a USB serial adapter, which keeps
working even when the SD card doesn't).

What the log shows:

- The Pi, the display and sound, the ROMs found and the files made from
  them, the console, the cartridge and the disks.
- TI-99/Sim's own messages (the ROMs it loads).
- If the emulation stops moving for 3 seconds, `Emulator has not moved for
  3 s; last seen:` and what it was doing. That line is the most useful one
  for a hang.

When something goes wrong, the most helpful report has:

1. What you did, step by step, and what happened.
2. The BMTI994A version and which Pi.
3. `bmti994a.log` from the card, with `enable_logging=file` (taking the
   card out right after the problem; the log is written as it goes).
4. Your `cmdline.txt` and `bmti994a.cfg`, and the list of files in `roms`.
5. If it involves a cartridge, disk or program, which one, or the file if
   it's free to share.
