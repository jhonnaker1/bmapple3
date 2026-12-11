# Testing and debugging BMApple3 on a PC

BMApple3 isn't tested in QEMU. On the Pi it runs bare metal, on the Circle
kernel with no Linux underneath, and QEMU's Raspberry Pi machines don't
emulate enough of the Pi (its VideoCore display, HDMI sound, USB and Wi-Fi
as BMApple3 uses them) to run it. There would be nothing to strace either:
strace follows a Linux program's system calls, and BMApple3 makes none.

What BMApple3 has instead is a **PC simulator** (`tools/hostsim`, from
BMCoco): the same emulator code that runs on the Pi (the Apple III core,
`src/apple3/`, and BMApple3's front end for it, `src/port/`), built as an ordinary program for
Linux or macOS, with a simulated display, sound, keyboard, joysticks and SD
card in place of the Pi's. Because it's an ordinary program, **gdb, lldb,
strace and the rest work on it** as on any other program.

## What it can and can't show

The simulator runs the Apple III's emulation with its boot ROM, disks,
hard disks, cards and serial port, the menu, settings, and BMApple3's
pacing and sound logic. It runs on the 128K stack a Circle core has, so a
function that needs more fails here as on the Pi. A
problem in any of those usually shows up in it too.

It does **not** run the Pi side: the Circle kernel, the Pi's display and
sound drivers, USB, Wi-Fi and Circle's network stack, and the SD card
driver. And a PC is much faster than a Pi: the simulator says nothing about
whether a Pi keeps up (the menu's speed line, on the Pi, does).

So the simulator is the first place to look, and if a problem doesn't show
up there, the Pi's log (at the end of this page) is the next.

## Setting it up

You need a C compiler, `make`, `git`, `curl`, `unzip` and Python 3. No
Raspberry Pi toolchain is needed for the simulator.

**Linux** (Debian, Ubuntu, Raspberry Pi OS):

```
sudo apt install build-essential git curl unzip python3 gdb strace
```

**macOS**: install Xcode's command line tools (`xcode-select --install`),
which include `clang`, `make`, `git` and the `lldb` debugger.

Get the source:

```
git clone https://github.com/jhonnaker1/bmapple3
cd bmapple3
```

(`git clone --recursive` also fetches circle-stdlib, which only the Pi
build needs.)

Build and run the tests:

```
tools/hostsim/run_tests.sh
```

Apple's boot ROM can't be shipped, so the tests take it from MAME's
`apple3.zip`, in the folder `BMAPPLE3_ROMS` names (`~/mame0281-arm64/roms`
by default); without it they stop:

```
BMAPPLE3_ROMS=~/mame/roms tools/hostsim/run_tests.sh
```

They fetch disks into `~/.cache/bmapple3`, checking their SHA-256:
Business BASIC 1.23 and the SOS 1.3 System Utilities (`.dsk`) and System
Utilities 1.1 (`.woz`) from the Asimov archive, and Chomp, Sandman,
Tic-Tac-Toe, Apple's dealer diagnostics and Confidence program from
apple3.org (left out if apple3.org can't be reached). The tests start SOS
and BASIC, type a program in and run it, write to disks (and check the
image afterwards), save and load states, start the games and steer
Sandman's player with the joystick, run the diagnostics' and Confidence
program's tests, print to the serial port and send to a TCP server, run Confidence with
the hardware-documented CPU timing (`timing=documented`), and check the menu, settings, the cards and the sound. The script's `text` command prints the Apple
III's text screen (its video memory) so the tests can read it. Before
them, `tools/a3run/units.cpp` tests chips of the core on their own (the
clock chip's interrupts, the 6522 counting lines, a mode changed partway
down the screen).

More tests run when their files are there:

| Variable              | Has                                               | Tests |
|-----------------------|---------------------------------------------------|-------|
| `BMAPPLE3_IMAGES`     | `bosboot.dsk`, `demodisk.dsk`, `apple3.hd`, `cpmboot.po` (and MAME's `a2cffa02.zip`, `a2aplcrd.zip` in `BMAPPLE3_ROMS`, and `chdman`) | BOS, the Apple /// Plus demonstrations, the CFFA card's hard disks (raw and MAME's CHD), CP/M on the Applicard and a state of it |
| (MAME's `a2cffa02.zip` in `BMAPPLE3_ROMS`) | Rob Justice's `sos_selector_hd.po` (16 MB) is fetched from GitHub | SOSHDBOOT starts SOS from the CFFA card's hard disk to Selector ///, set by `rom=` and chosen in the menu |
| `BMAPPLE3_ADTPRO=1`   | Java; ADTPro 2.1.0 is fetched                     | ADTPro's Apple III client lists the server's folder over the serial port, and receives a whole disk (its server opens a window) |

Each test runs in its own folder under `tools/hostsim/out/`, which stands
in for the SD card, with its log (`log.txt`) and screenshots (`.ppm`).

`BMAPPLE3_TEST_OPTS` adds options to every test's command line:
`BMAPPLE3_TEST_OPTS=timing=documented tools/hostsim/run_tests.sh` runs
them all with the hardware-documented CPU timing (one test, `doctiming`,
always does).

## Using it live

```
tools/hostsim/live.sh
```

then open <http://127.0.0.1:8064/> in a browser. The Apple III's screen,
sound, keyboard and gamepads are in the page, and F12 opens BMApple3's menu
as on the Pi. The simulator's SD card is `tools/hostsim/out/live`, set up
as the Pi's: the ROMs come from a folder of MAME's sets (`apple3.zip` and
the cards', unzipped; `~/mame0281-arm64/roms` by default), and the disks
the tests fetched go in its `disks` folder:

```
tools/hostsim/live.sh /path/to/your/mame/roms
```

Options from `cmdline.txt` go in `BMAPPLE3_CMDLINE`:

```
BMAPPLE3_CMDLINE="volume=50" tools/hostsim/live.sh
```

Its messages (the same as the Pi's log) go to the terminal. Ctrl+C stops it.

## Debugging it

### Where is it stuck? (gdb or lldb)

Start it live as above, get it into the state where it's stuck, and attach
a debugger to it from another terminal.

Linux:

```
sudo gdb -p $(pgrep -f build/bmapple3_sim)
(gdb) thread apply all bt
```

macOS:

```
lldb -p $(pgrep -f build/bmapple3_sim)
(lldb) thread backtrace all
```

The backtrace shows where each thread is, in BMApple3's and GSSquared's
source (the simulator is built with debugging information). When the
emulation is running normally, the main thread is somewhere under
`bmapple3_main()`: in `a3_run_frame()` (the Apple III running a frame, its
6502 in GSSquared's `execute_next()`), or in `keep_to_real_time()`. Type `continue` to let it go on, or `detach` and `quit` to leave it
running.

To run it under the debugger from the start instead, run it from its SD
card folder:

```
cd tools/hostsim/out/live
BMAPPLE3_LIVE=8064 BMAPPLE3_CMDLINE="root=." gdb ../../build/bmapple3_sim
(gdb) run < /dev/null
```

and press Ctrl+C in gdb when it's stuck.

### Scripts

The simulator can also run a script of key presses, typing and
screenshots on its standard input, with time measured in frames, so that a
problem can be repeated exactly. For example:

```
cd tools/hostsim/out/live
printf '300 shot screen.ppm\n310 key 0x45 1\n312 key 0x45 0\n340 shot menu.ppm\n341 quit\n' |
    BMAPPLE3_CMDLINE="root=." ../../build/bmapple3_sim
```

saves the screen at frame 300, presses F12 (USB HID usage 0x45) and
saves the menu at frame 340. The commands are listed at the top of
`tools/hostsim/host_sim.c`, and `tools/hostsim/run_tests.sh` has many
examples.

Useful settings, as environment variables:

| Variable                        | Does                                                       |
|---------------------------------|------------------------------------------------------------|
| `BMAPPLE3_CMDLINE`             | Options as in `cmdline.txt` (`root=.` is the SD card)      |
| `BMAPPLE3_REFRESH`             | The display's refresh rate (default 60)                    |
| `BMAPPLE3_SIM_RATE`            | The sound output's rate (48000 for a Pi 4 or 5's HDMI)     |
| `BMAPPLE3_IP`                  | Pretend the network is up with this address (from frame 100) |
| `BMAPPLE3_WIFI`                | Pretend Wi-Fi is running, with a few networks to choose from |
| `BMAPPLE3_REFRESH_LATER`       | Change the display's refresh rate to this at frame 30      |
| `BMAPPLE3_USB`                 | USB sticks plugged in from the start (1 to 3): the folders `usb/`, `usb2/` and `usb3/`; the script's `usb` command plugs one in or pulls it out |
| `BMAPPLE3_SOUND_MIN_MS`         | The board's shortest sound buffer, as the Pi 4 (32) and 5 (40) have |
| `BMAPPLE3_DEBUG_PC`            | Print the 6502's PC, the speed (as the menu shows it) and the 6522s' state each second |
| `BMAPPLE3_SIM_TYPE_FRAMES`     | Frames each typed key is held (and then let go), 3 by default |
| `BMAPPLE3_SIM_STACK_KB`        | Run the emulator on a stack this size, as a Circle core's 128K (the tests do) |
| `BMAPPLE3_SIM_REALTIME`        | Keep to real time, for a real server on the serial port |
| `BMAPPLE3_SIM_WORK_US`         | Make each frame's work take this long, as on a slower Pi |
| `BMAPPLE3_SIM_WAV`             | Write the sound played to this WAV file |
| `BMAPPLE3_SERIAL_DEBUG`        | Print the bytes going through the serial port |

## On the Pi itself

On the Pi there is no debugger or strace, but there is a log. Add
`enable_logging=file` to the line in `cmdline.txt`, and BMApple3 writes
`bmapple3.log` in the root of the SD card (and to the serial port: GPIO14
TX and GPIO15 RX at 115200 baud, for a USB serial adapter, which keeps
working even when the SD card doesn't).

What the log shows:

- The Pi, the display and sound, the boot ROM, the memory, the disks and
  cards, the serial port.
- A disk or ROM it can't use, and disks saved as `.woz`.
- If the emulation stops moving for 3 seconds, `Emulator has not moved for
  3 s; last seen:` and what it was doing. That line is the most useful one
  for a hang.

When something goes wrong, the most helpful report has:

1. What you did, step by step, and what happened.
2. The BMApple3 version and which Pi.
3. `bmapple3.log` from the card, with `enable_logging=file` (taking the
   card out right after the problem; the log is written as it goes).
4. Your `cmdline.txt` and `bmapple3.cfg`, and the list of files in
   `roms`.
5. If it involves a disk, which one, or the file if it's free to share.
