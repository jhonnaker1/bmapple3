# BMApple3 User Guide

BMApple3 turns a Raspberry Pi into an Apple III. It runs its own Apple III
emulator, ported from MAME's, on the bare hardware, so it starts in a
couple of seconds and can be switched off at any time.

## The SD card

| File or folder   | What it is                                                  |
|------------------|-------------------------------------------------------------|
| `kernel_2712.img`, `kernel8-rpi4.img`, `kernel8-32.img`, `kernel7.img`, `kernel.img` | BMApple3 for the Pi 5, 500 and 500+, the Pi 4 and Pi 400, the Pi 3 and Zero 2 W, the Pi 2, and the Pi Zero and Zero W |
| `bootcode.bin`, `start.elf`, `fixup.dat`, `start4.elf`, `fixup4.dat`, `armstub8-rpi4.bin`, `*.dtb`, `overlays/` | Raspberry Pi firmware |
| `config.txt`     | Raspberry Pi firmware settings                              |
| `video.txt`      | The display's mode, which `config.txt` includes (written by *Video*, *Mode*) |
| `cmdline.txt`    | BMApple3's options (see Options)                            |
| `bmapple3.cfg`   | Settings changed in BMApple3's menu (written by BMApple3)   |
| `roms/`          | The Apple III's boot ROM and the cards' ROMs: yours (see The ROMs) |
| `disks/`         | Floppy disk images                                          |
| `harddisks/`     | Hard disk images, for the CFFA 2.0 card                     |
| `states/`        | Saved states (`state0.a3s` to `state9.a3s`)                 |
| `printer/`       | What the Apple III sends to its serial port, with `serial=printer` |
| `screencaptures/` | Screen captures (made with the first one)                  |
| `profiles/`      | Your profiles' settings (see Profiles)                      |
| `bmapple3-manifest.txt` | What each release's files are, for the updater (see [UPDATER.md](UPDATER.md)) |
| `backup/`        | What the updater replaced                                   |
| `firmware/`      | Wi-Fi firmware                                              |
| `licenses/`      | The licences of the software in BMApple3                    |

Disk writes go to the image on the card a moment after the drive stops,
so the Pi can be switched off at any time (give it a few seconds after
saving).

## The ROMs

The Apple III starts from Apple's 4K boot ROM. It is copyrighted, so it
isn't on the card: copy `apple3.rom` (in MAME's `apple3.zip`) to the
`roms` folder. Without it BMApple3 says so on the screen and opens the
menu. The cards for the slots have ROMs of their own, which go in the same
folder; [ROMS.txt](ROMS.txt) (also `roms/README.txt` on the card) lists
them all and the MAME sets they are in.

*Boot ROM* under *Machine* (or `rom=` in `bmapple3.cfg`) starts the
Apple III from another boot ROM in the `roms` folder: `soshdboot.bin` is
Rob Justice's SOSHDBOOT, which starts SOS from a hard disk.

## Disks

SOS and the Apple III's software are Apple's and others', so there are no
disks on the card. Copy your disk images to the `disks` folder: 140K
images (`.dsk`, `.do`, `.po`, `.nib`) or bit-stream images (`.woz`, which
also hold copy-protected disks). A `.dsk` can be in DOS or ProDOS sector
order: BMApple3 tells which from what is on it. Many disks are on
[apple3.org](https://www.apple3.org/) and in the
[Asimov archive](https://mirrors.apple2.org.za/ftp.apple.asimov.net/images/apple3/).

*Disks* in the menu has the four drives: **.D1**, the Apple III's
built-in drive, and the external **.D2** to **.D4**. Choose one, then
*Insert a Disk...* and an image, or *Eject*. The Apple III starts SOS from
the disk in .D1: *Start from the Disk in .D1* (or *Switch the Apple III
Off and On*) after putting one in. With no disk in .D1 it says RETRY.

The Apple III writes to a disk as to a real one, and the image on the card
is updated when the drive stops. *Write-Protect Disks Put In* makes the
disks inserted from then on write-protected, as does an image that is
read only on the card. A disk written in a format a 140K image can't hold
(a test disk, a copy-protected one) is saved as a `.woz` beside it, which
the drive then uses; the log says so.

## Hard disks

The CFFA 2.0 CompactFlash card gives the Apple III two hard disks. Its
images are raw images of 512-byte sectors (`.hdv`, `.po`, `.img`, `.hd`),
or MAME's `.chd` hard disk images if they aren't compressed (MAME's
`chdman createhd` makes them so), read and written as MAME does. They go
in the `harddisks` folder: *Disks*, *Hard Disk 1* (or *2*), *Choose an
Image...*. If no slot has a CFFA card yet, choosing an image puts one in
slot 1. The card's ROM, `cffa20ee02.bin`, must be in `roms`.

A compressed `.chd` (as most are when downloaded) is made an
uncompressed one, or a raw image, with MAME's `chdman`:

```
chdman copy -c none -i apple3.chd -o apple3-uncompressed.chd
chdman extracthd -i apple3.chd -o apple3.hdv
```

SOS reaches a hard disk through a driver for the card in its
`SOS.DRIVER` file, added with the System Configuration Program. Rob
Justice's SOSHDBOOT boot ROM (`rom=soshdboot.bin`, in MAME's `apple3.zip`)
starts SOS from a hard disk itself, with no floppy, if the disk has SOS's
hard disk boot blocks and files on it, as the disk images in his
[soshdboot](https://github.com/robjustice/soshdboot) project have
(`sos_selector_hd.po` starts Selector ///). Choose it under *Machine*,
*Boot ROM*. It looks for the card from slot 4 down to slot 1 and stops
at a Titan /// Plus II card, as in MAME: put the hard disk card in a
higher slot than the Titan card (slot 4 and slot 1, say). It goes to the hard disk only with
ALPHA LOCK up (Caps Lock off) when the Apple III is switched on; with it
down (as BMApple3 starts) it starts from .D1 as the usual ROM does. Turn
off *Alpha Lock* under *Machine*, then *Switch the Apple III Off and On*.

## The machine

*Machine* in the menu has:

- **Memory**: 128K, 256K or 512K (256K to start with).
- **Slot 1** to **Slot 4**: a card in each, or none:
  - **CFFA 2.0 CompactFlash**: two hard disks (above);
  - **ThunderClock Plus**: a clock card, with the Pi's time (from the
    network, see below);
  - **PCPI Applicard (CP/M)**: a Z80 card with its own memory, for CP/M:
    start PCPI's CP/M boot disk from .D1;
  - **Focus Drive (IDE)** and **CMS SCSI II (hard disks)**: other hard
    disk cards, each with two hard disks as the CFFA has (only one hard
    disk card at a time);
  - **Titan /// Plus II**: adds a 128K language card and Apple II
    game I/O to the Apple III's Apple II emulation (start Apple's Apple II
    emulation disk). The Titan III Plus IIe startup disk found online is
    for the later //e card, which isn't emulated here or on MAME: its menu
    shows, but START APPLE //e EMULATION leaves a black screen;
  - **Microsoft SoftCard /// (CP/M)**: a Z80 card; start its CP/M disk
    from .D1;
  - **Mockingboard (sound)**: two AY-3-8910 sound chips, heard with the
    Apple III's own sound;
  - **Apple II Mouse Card**: the USB mouse, for software that looks for
    the card;
  - **Grafex-32 (graphics, F10)**: a uPD7220 graphics card with a screen
    of its own: F10 shows it in place of the Apple III's, and F10 again
    goes back. No software for it is known to survive, so it is there for
    programs of your own.

  These last six are MAME's; they have been tried only in the PC
  simulator so far, against MAME (see the CHANGELOG).

  Each needs its ROM in the `roms` folder; without it the menu says which
  file is missing and the slot stays empty.
- **Serial Port**: where the Apple III's serial port goes (below).
- **Boot ROM**: the Apple III's own (`apple3.rom`) or SOSHDBOOT
  (`soshdboot.bin`, which starts SOS from a hard disk). A change is saved
  and switches the Apple III off and on; if the ROM isn't in `roms`, the
  menu says so and nothing changes.
- **Alpha Lock (Caps Lock)**: the ALPHA LOCK key's state.
- **Turbo (as fast as it goes)**: runs the Apple III as fast as the Pi
  can, for long jobs.

A change of memory or card starts the Apple III afresh.

## The serial port

The Apple III's serial port (a 6551) sends and receives at the speed the
Apple III sets. *Machine*, *Serial Port* (or `serial=` in `bmapple3.cfg`)
says where it goes:

| Setting           | What it does |
|-------------------|--------------|
| `none`            | Nothing (to start with) |
| `printer`         | What the Apple III sends goes to `printer/serial.txt` on the card, as to a serial printer (SOS's `.PRINTER`) |
| `tcp:HOST:PORT`   | Connects to a server over the network, which then talks to the serial port |
| `listen:PORT`     | Waits for a connection on the Pi's PORT |

[ADTPro](https://adtpro.com/) transfers disks between a computer and the
Apple III over the serial port. With `serial=listen:PORT`, ADTPro's
*Serial IP* setting connects to the Pi's address and PORT. Start the
Apple III from ADTPro's SOS client disk (`ADTPROSOS`, in ADTPro's `disks`
folder); it lists the server's folder and receives whole disks into a
drive (*R*, the file's name, the drive). This has been tried in the PC
simulator, not yet on a Pi.

## Screen captures

**Shift+F12** saves the Apple III's picture as a PNG file in the card's
`screencaptures` folder: `000001-apple3-256k.png`, `000002-apple3-256k.png`
and so on (with the memory size). It is the picture in the monitor's
colour, without the menu, messages or the CRT effect. The web UI takes them
too, and shows and downloads them.

## Profiles

A profile is an Apple III of its own: its memory, cards, boot ROM and
timing, the disks in its drives, its serial port, its joystick and its
monitor. The display, sound and network settings and the saved states are
the same in all of them. BMApple3 starts with one, **Main**, whose settings
are in `bmapple3.cfg` in the root of the card.

*Profiles* in the menu has:

- **Switch to**: reboots into another profile.
- **New from the Settings Now**: a copy of the one running, with a name of
  its own, which then runs.
- **Rename** and **Delete**: Main can't be renamed or deleted, nor the
  profile running deleted. Deleting one leaves the disk images alone.

Each is a folder in `profiles`, with a `bmapple3.cfg` of its own. What you
change in the menu is saved in the profile running. BMApple3 starts with
the profile it last switched to.

## The menu

**F12** (or a gamepad's Home, or Select and Start together) opens the menu,
and the Apple III stops while it's open. The arrow keys (or the D-pad)
move, **Enter** (or A) chooses, **Esc** (or B) goes back, and F12 again
closes it.

| Item          | What it has |
|---------------|-------------|
| Disks         | Drives .D1 to .D4: insert, eject; the two hard disks; start from .D1; write-protect disks put in |
| Reset (CTRL-RESET) | CTRL-RESET: the Apple III starts again from its disk |
| Switch the Apple III Off and On | Starting it afresh |
| Save State, Load State | Ten slots for the whole Apple III (see Saved states) |
| Machine       | Memory, the slots, the serial port, ALPHA LOCK, turbo |
| Profiles      | Switch, make, rename and delete profiles |
| Joystick      | What moves the Apple III's joystick |
| Video         | Screen size, the display's mode, CRT effect, smooth scaling, disk lights, the monitor |
| Sound         | Volume, HDMI or the headphone jack |
| Network       | Ethernet or Wi-Fi, the web UI, the time zone and Sync Time Now |
| About         | Versions, the machine, the display, how fast the emulation runs |
| Reboot, Shut Down | The Pi |

The menu's last line shows how fast the emulation runs, as a percentage of
the real machine's speed. Under 100% the Pi can't keep up.

BMApple3's settings are kept in `bmapple3.cfg` (and a profile's own in the
profile's folder, for a profile other than Main).

### Saved states

*Save State* keeps the whole Apple III (its memory, processor, chips,
cards, and where each drive's head is) in one of ten slots, the files
`states/state0.a3s` to `state9.a3s`; *Load State* takes it back to that
moment. A state has the names of the disks that were in the drives and
on the CFFA card, not the disks themselves: loading it puts the same
images back as they are now (their changes are written to them when the
state is saved). A state also brings back the memory size and the cards
it was saved with (whose ROMs must be in `roms`). States are for the
BMApple3 version that saved them; another version refuses them.

A state can be loaded from the web UI too (clicking it).

## Keyboard

The Apple III's keys are where an American keyboard has them: letters,
digits and symbols are typed as they are.

| Key            | On the Apple III                                         |
|----------------|----------------------------------------------------------|
| Arrow keys, Escape, Tab, Return | The Apple III's                         |
| Backspace, Delete | The Apple III's DELETE                                  |
| Caps Lock      | ALPHA LOCK: a locking key, as on the Apple III, on to start with |
| Left Alt (or Windows key) | Open Apple                                    |
| Right Alt (or Windows key) | Solid Apple                                  |
| Numeric keypad | The Apple III's numeric keypad                           |
| F10            | The Grafex-32 card's screen, or the Apple III's again    |
| F11            | RESET; Ctrl+F11 is CTRL-RESET                            |
| F12            | BMApple3's menu; Shift+F12 saves a screen capture        |

The power key (a Pi 400's Fn+F10) shuts down.

## Joystick

The Apple III has two analog joystick ports, A and B. *Joystick* in the
menu sets what moves them (both together; programs read one or the other,
and Sandman reads port A):

- **USB Gamepad 1** or **2**: the left stick or D-pad moves; A and B are
  the joystick's two buttons.
- **GPIO Joystick 1** or **2**: a joystick wired to the GPIO header
  (below). Its fire button is the first button.
- **None**.

A D-pad or a switch joystick moves the stick all the way; an analog stick
moves it in between. Home, or Select and Start together, opens the menu.

**Joysticks on the GPIO header**: set `gpio_joysticks=1` in `cmdline.txt`,
then reboot. The wiring is BMC64's "GPIO Config 1". The pins are active low
(each switch connects the pin to ground) and BMApple3 turns on the Pi's
pull-ups:

| Signal | Joystick 1 (GPIO) | Joystick 2 (GPIO) |
|--------|-------------------|-------------------|
| Up     | 17                | 5                 |
| Down   | 18                | 6                 |
| Left   | 27                | 12                |
| Right  | 22                | 13                |
| Fire   | 23                | 19                |

In the menus either GPIO joystick moves the cursor and fire chooses, as a
gamepad's D-pad and A do. Ground is on pins 6, 9, 14, 20, 25, 30, 34 or 39
of the header. These are digital (switch) joysticks, like an Atari-style
stick.

## Display

The Apple III's picture is 560 by 192 dots; its lines are shown twice,
filling a 4:3 screen as its monitor did. The display is set to
720p at 60 Hz; on a Pi 4 or 5 BMApple3 sets it to 60 Hz itself (see
[PI4.md](PI4.md)), close to the Apple III's 59.94.

*Video*, *Monitor* shows the colours (as on a colour monitor, the Apple
III's 16 colours) or a green, amber or white monitor. *Show Disk Lights*
shows which drive is running at the bottom of the screen.

*Video*, *Mode* changes the display's mode after a reboot: 720p or 1080p,
or composite video (below), and on the Pi 5 its resolution. It is kept in
`video.txt`. A `config.txt` from BMApple3 0.2.0 or earlier sets the mode
itself: the menu offers to change it, and keeps the old one as
`config.txt.bak`.

### Composite video

The Pi Zero, Zero 2 W, 2, 3 and the Pi 4 B can use a TV or monitor with a
composite (RCA) input instead of HDMI. This hasn't been tested with BMApple3
yet. The Pi 5 needs HDMI.

1. With an HDMI display connected, choose *Video*, *Mode*, *Composite NTSC*
   or *Composite PAL*. Without one, change `sdtv_mode` in `video.txt` in a
   computer: `0` is NTSC (as the card comes), `2` is PAL; the Pi 4 B also
   needs the line `enable_tvout=1` there.
2. Switch off, and connect the video cable: to the Pi 2, 3 and 4's 3.5 mm
   jack (with a cable made for the Pi: others can have the wires in another
   order), the Pi Zero's two "TV" pads, or the Zero 2 W's test pads on its
   underside.
3. Unplug HDMI and switch on: the Pi uses composite when it finds no HDMI
   display.

If there is no picture, add `enable_tvout=1` to the end of `video.txt`. If
the edges are cut off, make *Video*, *Screen Size* smaller (90% usually
does). If the picture is too narrow on NTSC, add `aspect=1.125` to the line
in `cmdline.txt`; on PAL, `aspect=0.9375` makes it fill the screen's height.

On the Pi 2, 3 and 4 the sound comes from the same jack; if there is none,
add `audio_out=headphones` to `cmdline.txt`. The Pi Zero and Zero 2 W have no
headphone jack, so they have no sound with composite video.

## USB sticks

Disk images can also be on USB sticks (FAT32, FAT16 or exFAT, up to three). While
one is plugged in, the card's top folder in the menu's file browser has a
folder for it: **USB:** for the first stick plugged in, then **USB2:** and
**USB3:**. Go into it to choose a file on the stick; **..** at its top
goes back to the card. Pulling a stick out takes the disks loaded from it
out of their drives.

## Networking and the web UI

BMApple3 can join your network over Ethernet or Wi-Fi and serve a web page
for managing the SD card from any browser on the same network, so files can
be copied to and from the Pi without taking the card out. It is the web UI
from BMC64.

Turn it on in the menu's *Network*. For Ethernet, set *Network* to Ethernet
and reboot. For Wi-Fi, choose *Scan for Wi-Fi Networks*: the first time,
it offers to switch Wi-Fi on and reboot; after that it lists the networks
it can hear, strongest first. Pick yours: it fills in *Wi-Fi Network*, and
if the network needs a password, *Wi-Fi Password* is next. Then reboot.
Set *Wi-Fi Country* to your two letter country code too; it decides which
channels are allowed. A hidden network can be typed in under *Wi-Fi
Network* instead. Or, in `cmdline.txt` (on the same single line as the
other options):

- Ethernet: `network=ethernet`
- Wi-Fi: `network=wifi`, and copy `wpa_supplicant.conf.example` to
  `wpa_supplicant.conf` in the root of the card with your network's name,
  password and country.

Wi-Fi needs the files in the `firmware` folder, which `build_sdcard.sh` puts
there.

Once the Pi has an address, it is shown at the bottom of the screen for a
few seconds (`Web UI: http://192.168.1.50/`) and written to the log.
Open that address in a browser.

The web UI has:

- **Dashboard**: the Pi's model, address, uptime, temperature, power and
  throttling warnings and free space on the card. Buttons to **Restart**
  the Apple III (as switching it off and on), **Reboot** BMApple3, **Shut
  Down** (the Pi halts; switch it off, then on again to restart; a Pi 400
  switches itself off, and its power key starts it again), and **Disable
  Web UI** until the next reboot. It also shows what is in the Apple III's
  floppy drives, with a button to **Eject** each, and **Take Screen Capture**
  saves the Apple III's picture.
- **Files**: browse the SD card and USB sticks (a button for each drive
  while a stick is plugged in; reload the page after plugging one in);
  upload (or drag and drop) files into a folder, download, rename, delete,
  and create folders. Clicking a disk image **starts it**: it goes in .D1
  and the Apple III starts from it; clicking a saved state (`.a3s`) loads
  it. A floppy image's **Actions** also put it in a drive **while the Apple
  III runs**, for a program's second disk (the menu closes, if it is open).
  Hard disks are changed in the menu.
  `cmdline.txt`, `config.txt`, `video.txt`,
  `bmapple3.cfg` and `wpa_supplicant.conf` can be **edited** in the
  browser; changes take effect after a reboot, and the previous version is
  kept as `.bak`.
- **Screen Captures**: see, download and delete them (the Dashboard takes them).
- **Profiles**: switch to one (the Pi reboots), make, rename and delete
  them, and edit their settings.
- **Update**: installs a BMApple3 release zip that you downloaded (see
  [UPDATER.md](UPDATER.md)).

Uploads can't overwrite `cmdline.txt`, `config.txt`, `video.txt` or
`wpa_supplicant.conf` (edit them instead), or anything in `firmware`. Everything else, including
the kernels, can be replaced, so a new build of BMApple3 can be uploaded and
started with **Reboot**. A mistake in `cmdline.txt` or `config.txt` can stop
the Pi starting, and then needs the card in a computer (the `.bak` copy
makes that easy).

The web UI is open to anyone on your network. To protect it with a PIN, set
`webui_pin=1234` in `cmdline.txt`; the browser then asks for a user name
(anything) and the PIN. To network without the web UI, set `webui=0`.

The network also sets the Pi's clock, which the Apple III's clock and the
ThunderClock Plus show, and gives files saved on the card the right date
and time. Set `timezone` to your offset from UTC in minutes, for example
`timezone=600` for UTC+10. *Network*, *Sync Time Now* shows when the
clock was last set, and sets it again.

## Options

`cmdline.txt` is a single line of `name=value` options separated by spaces.
BMApple3's menu saves the options it changes to `bmapple3.cfg`, one
`name=value` per line, and those win over `cmdline.txt`. Either file can be
edited from the web UI.

| Option              | Values                       | Default  | What it does |
|---------------------|------------------------------|----------|--------------|
| `disk1` to `disk4`  | a path on the card           | none     | The disks in .D1 to .D4 (Disks) |
| `hd1`, `hd2`        | a path on the card           | none     | The CFFA card's hard disks (Disks, Hard Disk 1 and 2) |
| `slot1` to `slot4`  | `cffa2`, `thclock`, `applicard`, `focusdrive`, `cmsscsi`, `titan3plus2`, `softcard3`, `mockingboard`, `mouse`, `grafex`, none | none | The card in each slot (Machine, Slot 1 to 4) |
| `ram`               | `128`, `256`, `512`          | `256`    | The Apple III's memory in K (Machine, Memory) |
| `rom`               | a file in `roms`             | `apple3.rom` | The boot ROM |
| `timing`            | `mame`, `documented`         | `mame`   | How the CPU's speed is worked out: as MAME does, or as Apple's own documents show the hardware doing it (see How close it is to a real Apple III) |
| `serial`            | `none`, `printer`, `tcp:HOST:PORT`, `listen:PORT` | `none` | The serial port (Machine, Serial Port) |
| `write_protect`     | `0`, `1`                     | `0`      | Disks put in are write-protected (Disks, Write-Protect Disks Put In) |
| `joystick`          | `pad1`, `pad2`, `gpio1`, `gpio2`, `none` | `pad1` | What moves the joystick (Joystick) |
| `gpio_joysticks`    | `0`, `1`                     | `0`      | Joysticks on the GPIO header |
| `palette`           | `0` to `3`                   | `0`      | The monitor (Video, Monitor): colour, green, amber, white |
| `disk_activity`     | `0`, `1`                     | `1`      | The disk lights (Video, Show Disk Lights) |
| `aspect`            | number                       | `1.0`    | Multiplies the width of the picture |
| `scale`             | 0.1 to 1.0                   | `1.0`    | Height of the picture as a fraction of the screen (Video, Screen Size; less for a TV that cuts off the edges) |
| `smooth`            | `0`, `1`                     | `0`      | Bilinear filtering instead of sharp pixels |
| `crt_shader`        | `0`, `1`                     | `0`      | CRT look (scanlines) from BMC64 |
| `crt_curvature`     | `0`, `1`                     | `0`      | With `crt_shader`, a curved screen |
| `crt_gpu`           | `0`, `1`                     | `1`      | Pi 4 and 5: the 3D GPU draws the smooth and CRT pictures; `0` has the ARM draw them (see [PI4.md](PI4.md)) |
| `resolution`        | `auto`, `1920x1080`, `1280x720` | `auto` | Pi 5 only (Video, Mode), with `video_driver=kms`: the display's resolution; `auto` keeps the one the firmware chose (the Pi 5's firmware ignores `hdmi_mode`) |
| `video_driver`      | `kms`, `hvs`, `firmware`     | `kms`    | Pi 4 and 5: `kms` runs the display at 60 Hz; `hvs` leaves the mode set in `video.txt`; `firmware` uses the firmware's framebuffer, if the others give trouble (see [PI4.md](PI4.md) and [PI5.md](PI5.md)) |
| `volume`            | 0 to 100                     | `100`    | Sound volume |
| `audio_out`         | `auto`, `hdmi`, `headphones` | `auto`   | Where the sound goes (`auto`: HDMI, or the headphone jack if the display takes no sound) |
| `audio_buffer_ms`   | 20 to 500                    | `60`     | Sound buffer; raise it if the sound breaks up (at least 40 on the Pi 5 and 32 on the Pi 4: a shorter one is raised to that, as their HDMI sound takes whole blocks) |
| `task_time_us`      | microseconds                 | `1000` (Pi 4 and 5), `0` (older) | The least time the network, Wi-Fi and the web UI get each frame; `0` is one turn a frame |
| `enable_logging`    | `off`, `uart`, `file`        | `off`    | Where the log goes (see Logging) |
| `network`           | `off`, `ethernet`, `wifi`    | `off`    | Networking (see Networking and the web UI) |
| `webui`             | `0`, `1`                     | `1`      | Web UI when networking is on |
| `webui_pin`         | digits                       | none     | PIN for the web UI |
| `timezone`          | minutes east of UTC          | `0`      | Time zone for the network clock |
| `usbpowerdelay`     | milliseconds                 | Circle's | Circle: wait for USB devices to power up (by default 300 ms, 510 ms behind a hub) |

## Logging

BMApple3 logs what it is doing, which helps when something doesn't work:
the version, the display and sound set up, the ROMs found, the disks and
cards, devices coming and going, the serial port and network status, and how much
time the SD card took (`card:`, every 10 seconds in which it was used).
Choose where it goes with `enable_logging` in `cmdline.txt`:

- **Off** (the default, also when `enable_logging` isn't set): no log.
- **UART**: the serial port, GPIO14 TX and GPIO15 RX at 115200 baud
  (all boards, the Pi 5 too). Needs a USB serial adapter.
- **File**: the serial port, and `bmapple3.log` in the root of the SD
  card. The file starts with what was logged since boot, is written to the
  card every few seconds (and is complete after a crash, a hang or
  switching off), and starts again at boot once it is over 1 MB. Download
  it from the web UI's file manager to send with a bug report. Writing it
  costs a little time, so switch it off once you have what you need.

## How close it is to a real Apple III

BMApple3's Apple III is MAME's, and MAME is what it is checked against:
the boot ROM, SOS, Business BASIC, the System Utilities, games, CP/M on
the Applicard, and Apple's dealer diagnostics and Confidence program,
whose memory, disk, video and keyboard tests pass as they do on MAME, with
their screens the same pixel for pixel. Where BMApple3 and MAME differ:

- The diagnostics' sound test plays its tone about 20% higher than MAME
  does (840 Hz against 701; the bells are the same). The timing worked out
  from Apple's own schematics and timing PROMs gives 839 Hz too (see
  `timing=documented` below), so MAME is likely the one that is off here.
- The clock chip's time is the Pi's: setting it from the Apple III is
  ignored, and its interrupts come as the Pi's clock ticks over.
- The Confidence program's disk switch test passes here; MAME's drive
  never shows the disk going out, so MAME waits there.

Without a real Apple III to compare, it isn't known for certain which is
right in these cases.

**`timing=documented`** (hardware-documented timing) times the 6502 as Apple's Level 2 Service Reference
Manual (1982) shows the hardware doing it, from its schematics and the
equations of the timing PROM (342-0046) and the video scan ROM (341-0030):
in 2 MHz mode, only accesses to RAM wait for the video while the screen is
drawn or the memory refreshed; the ROM and most I/O don't, and the 6522s,
the 6551 and the clock chip are always run at 1 MHz. MAME (and BMApple3 by
default) instead slows every cycle while a line is drawn. For most
software the two come out within a percent or two of each other: the
tests pass both ways. It is off by default as MAME is BMApple3's reference,
and it hasn't been compared with a real Apple III. It isn't cycle-exact
either: the 1 MHz wait for the 6522s, 6551 and clock chip is simplified.
It also has the status PROM 342-0043's wait state: in 2 MHz mode, the
instruction after an extended indirect access (an X-byte with bit 7 set)
is fetched twice, while the bank latch goes back to the bank register
(traced through the manual's wire list).

## Troubleshooting

**"No boot ROM" on the screen**: copy `apple3.rom` to the `roms` folder
(see [ROMS.txt](ROMS.txt)) and reboot.

**The Apple III says RETRY**: there is no disk in .D1, or not one it can
start from. Put a SOS boot disk in .D1 (*Disks*) and choose *Start from
the Disk in .D1*.

**A card stays out of its slot**: its ROM isn't in `roms`; the menu and the
log say which file it needs.

**No picture**: uncomment `hdmi_safe=1` in `config.txt`. If that works, your
display doesn't accept 720p at 60 Hz; try another *Video*, *Mode*, or another
`hdmi_mode` in `video.txt`.

**No sound over HDMI**: try `hdmi_drive=2` in `config.txt`, or
`audio_out=hdmi` in `cmdline.txt`.

**Sound breaks up, or the menu's speed line is under 100%**: the Pi can't
keep up. Try a faster Pi, and for the sound alone, raise `audio_buffer_ms`
in `cmdline.txt`, e.g. to 100.

**Letters come out in capitals only**: ALPHA LOCK is on, as it is when an
Apple III starts. Press Caps Lock.

**The keys type the wrong characters**: the keyboard map is for a US
layout PC keyboard (see Keyboard).

**The TV cuts off the top and bottom of the picture or the menu**: many TVs
enlarge the picture and crop its edges (overscan). Make *Video*, *Screen
Size* smaller (90% usually does), or turn overscan off on the TV ("Just
Scan", "Screen Fit" or "1:1").

**Keyboard or gamepad not working**: unplug it and plug it in again;
devices can come and go while the emulator runs. Some keyboards need a
longer `usbpowerdelay` (add `usbpowerdelay=1000` to `cmdline.txt`).

**8BitDo M30 2.4G buttons are wrong**: its receiver can be left in Switch
mode, where it acts as a Switch Pro controller. With the pad connected,
hold Home (the heart) and D-pad Down for 5 seconds until the LEDs flash; it
goes back to its own mode and keeps it.
