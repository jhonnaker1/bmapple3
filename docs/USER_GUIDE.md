# BMTI994A User Guide

BMTI994A turns a Raspberry Pi into a Texas Instruments TI-99/4A home
computer. It runs the TI-99/Sim emulator on the bare hardware, so it starts
in a couple of seconds and can be switched off at any time.

## The SD card

| File or folder   | What it is                                                  |
|------------------|-------------------------------------------------------------|
| `kernel8-rpi4.img`, `kernel_2712.img`, `kernel8-32.img`, `kernel7.img`, `kernel.img` | BMTI994A for the Pi 4 and Pi 400, the Pi 5, 500 and 500+, the Pi 3 and Zero 2 W, the Pi 2, and the Pi Zero and Zero W |
| `bootcode.bin`, `start.elf`, `fixup.dat`, `start4.elf`, `fixup4.dat`, `armstub8-rpi4.bin`, `*.dtb`, `overlays/` | Raspberry Pi firmware |
| `config.txt`     | Raspberry Pi firmware settings: the display mode            |
| `cmdline.txt`    | BMTI994A's options (see Options)                            |
| `bmti994a.cfg`   | Settings changed in BMTI994A's menu: the TI's and BMTI994A's (written by BMTI994A) |
| `roms/`          | The TI's ROMs: yours (see The TI's ROMs), and the files BMTI994A makes from them |
| `cartridges/`    | Cartridges                                                  |
| `disks/`         | Disk images                                                 |
| `snapshots/`     | Saved states                                                |
| `firmware/`      | Wi-Fi firmware                                              |
| `licenses/`      | The licences of the software in BMTI994A                    |

A disk the TI has written to is written back to its image on the card two
seconds after the TI stops using its disks, and BMTI994A pushes everything
out to the card every second, so the Pi can be switched off at any time
(give it a few seconds after saving).

## The TI's ROMs

The TI's operating system and TI BASIC are in its console's ROM and GROMs,
which are Texas Instruments' and copyrighted, so they aren't on the card.
Copy yours to the `roms` folder; [ROMS.txt](ROMS.txt) (also
`roms/README.txt` on the card) says which files. MAME's sets work as they
are, unzipped: `ti99_4a` for the console, `ti99_fdc` for the Disk
Controller, `ti99_speech` for the Speech Synthesizer. When it starts,
BMTI994A makes TI-99/Sim's files from them (`TI-994A.ctg`, `ti-disk.ctg`
and `spchrom.bin`); once they're made, the dumps can go.

Without a console ROM, BMTI994A says so; copy the ROMs (the web UI can, over
the network) and reboot.

The console starts on its title screen: press a key, then 1 for TI BASIC
(or the number of the cartridge's program).

## Cartridges

*Cartridge* in the menu, *Insert a Cartridge...*: the TI starts again with
it, as when a cartridge is plugged into a real one (it is kept in the slot
when BMTI994A starts again). *Take the Cartridge Out* starts the TI again
without it.

Cartridges are TI-99/Sim's `.ctg` files, or the ROM files other emulators
use: `name-C.bin` (the ROM at >6000, in banks of 8K if it's bigger),
`name-D.bin` (its second bank, for cartridges dumped that way) and
`name-G.bin` (its GROMs), or `name-8.bin` and `name-9.bin` (bank switched
ROMs, `9` with its banks the other way round). Choose any of a cartridge's
files: BMTI994A makes `name.ctg` from them in the `cartridges` folder,
which is what is used from then on. A `.dat` recipe (TI-99/Sim's
`convert-ctg` format, naming files in the same folder) is made into a
`.ctg` too.

Mini Memory and other cartridges with battery backed memory keep it in a
`.ram` file in the root of the card.

## Disks

The TI's disks need its Disk Controller, whose ROM goes in `roms` too. With
it, *Disks* in the menu has the three drives, DSK1 to DSK3: *Insert a
Disk...* and choose an image: `.dsk` (V9T9 sector dumps or PC99 track
dumps), `.hfe` or `.pc99`. In TI BASIC, `OLD DSK1.NAME` loads a program and
`SAVE DSK1.NAME` saves one; cartridges like Editor/Assembler and
Extended BASIC load programs from disks.

TI's Disk Controller reads single density disks only, as on a real TI:
single sided (90 KB images) and double sided (180 KB). A double density
image (360 KB) gives `I/O ERROR 02`. Its files can often be copied onto a
180 KB image on a PC, if they fit.

Extended BASIC runs `DSK1.LOAD` by itself when it starts, if there is one;
put a disk in DSK2 to get to its prompt first.

## USB sticks

Cartridges and disk images can also be on USB sticks (FAT32 or FAT16, up
to three). While one is plugged in, the card's top folder in the menu's
file browser has a folder for it: **USB:** for the first stick plugged in,
then **USB2:** and **USB3:**. Go into it to choose a file on the stick;
**..** at its top goes back to the card. A stick plugged in while the
browser shows the card's top folder appears once the folder is opened
again.

A cartridge is read when it goes in (and made into a `.ctg` in the card's
`cartridges` folder), so it stays in the slot when the stick is pulled out.
Pulling a stick out takes the disks loaded from it out of their drives.
What the TI writes to a disk reaches the stick two seconds after the disk
drive stops, as on the card, so wait that long before pulling it out.
`bmti994a.cfg` keeps the disks, so they go in again at the next boot if
the stick is in.

## Saved states

*Save State* keeps the whole machine (its memory, chips and CPU, the
cartridge and the disks in its drives) in one of four slots, in the card's
`snapshots` folder; *Load State* brings it back exactly as it was.

## The menu

**F12** (or a gamepad's Home, or Select and Start together) opens the menu,
and the TI stops while it's open. The arrow keys (or the D-pad) move,
**Enter** (or A) chooses, **Esc** (or B) goes back, and F12 again closes it.

| Item          | What it has |
|---------------|-------------|
| Cartridge     | Insert a cartridge, or take it out |
| Disks         | DSK1 to DSK3: insert, eject |
| Save State, Load State | Four slots |
| Restart       | Switching the TI off and on |
| Machine       | The console ROM, the TV standard (NTSC or PAL), the Speech Synthesizer, the Disk Controller, Alpha Lock |
| Joysticks     | What the TI's two joysticks are |
| Video         | Screen size, frame lock, CRT effect, smooth scaling, disk activity, colours, the sprite limit |
| Sound         | Volume, HDMI or the headphone jack |
| Network       | Ethernet or Wi-Fi, the web UI |
| About         | Versions, the machine, the display, how fast the emulation runs |

The menu's last line shows how fast the emulation runs, as a percentage of
the real machine's speed. Under 100% the Pi can't keep up.

Changes under *Machine* start the TI again. All the settings are kept in
`bmti994a.cfg`.

## Keyboard

The TI-99/4A's keyboard has 48 keys; everything else is typed with Shift,
Ctrl or Fctn. A PC keyboard is mapped to it like this (for a US layout
keyboard):

| PC key                   | On the TI                                         |
|--------------------------|---------------------------------------------------|
| Letters, digits, Space, Enter, `= / ; , .` | The same keys                   |
| Shift, Ctrl              | Shift, Ctrl                                       |
| Alt (or Windows/Command) | Fctn                                              |
| Caps Lock                | Alpha Lock: it stays down until pressed again, as the TI's latching key |
| Symbols                  | Typed the TI's way: `"` is Fctn P, `'` Fctn O, `[ ]` Fctn R and T, `{ }` Fctn F and G, `\ |` Fctn Z and A, `` ` ~`` Fctn C and W, `?` Fctn I, `_` Fctn U, `-` Shift / |
| Arrow keys               | Fctn E, S, D, X: the cursor                       |
| Backspace                | Fctn S (back a character)                         |
| Delete, Insert           | Fctn 1 (DEL), Fctn 2 (INS)                        |
| F1 to F9                 | Fctn 1 to Fctn 9: DEL, INS, ERASE, CLEAR (the break key), BEGIN, PROC'D, AID, REDO, BACK |
| F10                      | Fctn = (QUIT: the TI starts again)                |
| Esc                      | Fctn 9 (BACK)                                     |
| Tab                      | Fctn 7 (AID)                                      |
| Home, Page Up, Page Down, End | Fctn 5 (BEGIN), 6 (PROC'D), 4 (CLEAR), 8 (REDO) |
| Pause                    | Fctn 4 (CLEAR)                                    |

F12 is BMTI994A's menu. The power key (a Pi 400's Fn+F10) shuts down.

TI BASIC wants its commands in capitals: keep Alpha Lock down (it is when
BMTI994A starts, as most TI owners kept it). Lower case letters are shown
as small capitals, as on the TI.

## Joysticks

The TI has two joysticks. *Joysticks* in the menu sets what each is:

- **USB Gamepad 1** or **2**: the left stick or D-pad moves; A or B fires.
- **GPIO Joystick 1** or **2**: a joystick wired to the GPIO header (below).
- **Arrow Keys**: the cursor keys move and Right Ctrl fires (the arrow keys
  are then not the cursor).

By default gamepad 1 is joystick 1 and gamepad 2 joystick 2. A gamepad's
other buttons are keys games ask for:

| Gamepad button     | TI                                  |
|--------------------|-------------------------------------|
| A, B               | Fire                                |
| X                  | Space                               |
| Y, Start           | Enter                               |
| L, R               | 1 and 2 (the number of players, in many games) |
| Home, Select+Start | BMTI994A's menu                     |

**Joysticks on the GPIO header**: set `gpio_joysticks=1` in `cmdline.txt`,
then reboot. The wiring is BMC64's "GPIO Config 1". The pins are active low
(each switch connects the pin to ground) and BMTI994A turns on the Pi's
pull-ups:

| Signal | Joystick 1 (GPIO) | Joystick 2 (GPIO) |
|--------|-------------------|-------------------|
| Up     | 17                | 5                 |
| Down   | 18                | 6                 |
| Left   | 27                | 12                |
| Right  | 22                | 13                |
| Fire   | 23                | 19                |

In the menus either GPIO joystick moves the cursor and fire chooses, as a
gamepad's D-pad and A do.

Ground is on pins 6, 9, 14, 20, 25, 30, 34 or 39 of the header. These are
digital (switch) joysticks, like an Atari-style stick with an adapter. The
TI's own joysticks share one 9-pin plug between two sticks, so they need an
adapter (or their wires) to reach the GPIO pins above.

## Display and timing

An American TI-99/4A (NTSC) shows 59.94 frames a second, a European one
(PAL, *Machine*, *TV Standard*) 50. When the display's refresh rate is
within 2% of the TI's, each frame is shown on exactly one display refresh,
which gives perfectly smooth scrolling. Otherwise the emulation keeps exact
time and frames are shown as they come. `config.txt` sets the display to
720p at 60 Hz; for a PAL TI choose `hdmi_mode=19` (50 Hz). On a Pi 4 or 5
BMTI994A sets the display to the TI's exact rate itself (see
[PI4.md](PI4.md)). `vsync=on` or `vsync=off` in `cmdline.txt` (or *Frame
Lock* in the menu) forces one or the other.

The picture is the TMS9918A's 256x192 pixels with a border in its backdrop
colour round it, as a TV showed it, at 4:3. The TMS9918A makes its colours
as a TV signal, so emulators differ on them: *Video*, *Colours* chooses
TI-99/Sim's, a measured TMS9918A's (the default), pure colours, or black
and white. The TMS9918A shows at most four sprites on a line, and games
that use more make them flicker; *Four Sprites a Line* off shows them all.

## Networking and the web UI

BMTI994A can join your network over Ethernet or Wi-Fi and serve a web page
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
  the TI (as switching it off and on), **Reboot** BMTI994A, **Shut
  Down** (the Pi halts; switch it off, then on again to restart; a Pi 400
  switches itself off, and its power key starts it again), and **Disable
  Web UI** until the next reboot.
- **Files**: browse the SD card and USB sticks (a button for each drive
  while a stick is plugged in; reload the page after plugging one in);
  upload (or drag and drop) files into a
  folder, download, rename, delete, and create folders. Clicking a
  cartridge (`.ctg`, or a cartridge's ROM file) **starts it**: it goes in
  the slot and the TI starts again; clicking a disk image puts it in DSK1.
  `cmdline.txt`, `config.txt`, `bmti994a.cfg` and `wpa_supplicant.conf`
  can be **edited**
  in the browser; changes take effect after a reboot, and the previous
  version is kept as `.bak`.

Uploads can't overwrite `cmdline.txt`, `config.txt` or `wpa_supplicant.conf`
(edit them instead), or anything in `firmware`. Everything else, including
the kernels, can be replaced, so a new build of BMTI994A can be uploaded and
started with **Reboot**. A mistake in `cmdline.txt` or `config.txt` can stop
the Pi starting, and then needs the card in a computer (the `.bak` copy
makes that easy).

The web UI is open to anyone on your network. To protect it with a PIN, set
`webui_pin=1234` in `cmdline.txt`; the browser then asks for a user name
(anything) and the PIN. To network without the web UI, set `webui=0`.

The network also sets the Pi's clock, so files saved on the card get the
right date and time. Set `timezone` to your offset from UTC in minutes, for
example `timezone=600` for UTC+10.

## Options

`cmdline.txt` is a single line of `name=value` options separated by spaces.
BMTI994A's menu saves the options it changes to `bmti994a.cfg`, one
`name=value` per line, and those win over `cmdline.txt`. Either file can be
edited from the web UI.

| Option              | Values                       | Default  | What it does |
|---------------------|------------------------------|----------|--------------|
| `aspect`            | number                       | `1.0`    | Multiplies the width of the picture |
| `disk_activity`     | `0`, `1`                     | `1`      | While the TI uses its disks, a light and DSK at the bottom left (Video, Show Disk Activity) |
| `scale`             | 0.1 to 1.0                   | `1.0`    | Height of the picture as a fraction of the screen (Video, Screen Size; less for a TV that cuts off the edges) |
| `smooth`            | `0`, `1`                     | `0`      | Bilinear filtering instead of sharp pixels |
| `crt_shader`        | `0`, `1`                     | `0`      | CRT look (scanlines) from BMC64 |
| `crt_curvature`     | `0`, `1`                     | `0`      | With `crt_shader`, a curved screen |
| `crt_gpu`           | `0`, `1`                     | `1`      | Pi 4 and 5: the 3D GPU draws the smooth and CRT pictures; `0` has the ARM draw them (see [PI4.md](PI4.md)) |
| `vsync`             | `auto`, `on`, `off`          | `auto`   | Lock frames to the display (see Display and timing) |
| `resolution`        | `auto`, `1920x1080`, `1280x720` | `auto` | Pi 5 only, with `video_driver=kms`: the display's resolution; `auto` keeps the one the firmware chose (the Pi 5's firmware ignores `hdmi_mode`) |
| `video_driver`      | `kms`, `hvs`, `firmware`     | `kms`    | Pi 4 and 5: `kms` runs the display at the TI's exact frame rate; `hvs` leaves the mode set in `config.txt`; `firmware` uses the firmware's framebuffer, if the others give trouble (see [PI4.md](PI4.md) and [PI5.md](PI5.md)) |
| `sound`             | `0`, `1`                     | `1`      | Sound on or off |
| `palette`           | `0` to `3`                   | `1`      | The colours (Video, Colours): TI-99/Sim's, a TMS9918A's measured, pure colours, black and white |
| `sprite_limit`      | `0`, `1`                     | `1`      | At most four sprites on a line, as the TMS9918A (Video); `0` stops games flickering |
| `volume`            | 0 to 100                     | `100`    | Sound volume |
| `audio_out`         | `auto`, `hdmi`, `headphones` | `auto`   | Where the sound goes (`auto`: HDMI, or the headphone jack if the display takes no sound) |
| `audio_buffer_ms`   | 20 to 500                    | `60`     | Sound buffer; raise it if the sound breaks up (at least 40 on the Pi 5 and 32 on the Pi 4: a shorter one is raised to that, as their HDMI sound takes whole blocks) |
| `task_time_us`      | microseconds                 | `1000` (Pi 4 and 5), `0` (older) | The least time the network, Wi-Fi and the web UI get each frame; `0` is one turn a frame |
| `gpio_joysticks`    | `0`, `1`                     | `0`      | Joysticks on the GPIO header |
| `joy1`, `joy2`      | `pad1`, `pad2`, `gpio1`, `gpio2`, `keys`, `none` | `pad1`, `pad2` | What the TI's joysticks are (Joysticks) |
| `console`           | path                         | `TI-994A.ctg` | The console ROM cartridge (Machine, Console ROM) |
| `pal`               | `0`, `1`                     | `0`      | A European TI: 50 Hz (Machine, TV Standard) |
| `speech`            | `0`, `1`                     | `1`      | The Speech Synthesizer, if its ROM is there |
| `disk_controller`   | `0`, `1`                     | `1`      | The Disk Controller, if its ROM is there |
| `alpha_lock`        | `0`, `1`                     | `1`      | Alpha Lock down when the TI starts (Caps Lock changes it) |
| `cartridge`         | path                         | none     | The cartridge in the slot (Cartridge) |
| `dsk1` to `dsk3`    | path                         | none     | The disk images in the drives (Disks) |
| `enable_logging`    | `off`, `uart`, `file`        | `off`    | Where the log goes (see Logging) |
| `network`           | `off`, `ethernet`, `wifi`    | `off`    | Networking (see Networking and the web UI) |
| `webui`             | `0`, `1`                     | `1`      | Web UI when networking is on |
| `webui_pin`         | digits                       | none     | PIN for the web UI |
| `timezone`          | minutes east of UTC          | `0`      | Time zone for the network clock |
| `usbpowerdelay`     | milliseconds                 | Circle's | Circle: wait for USB devices to power up (by default 300 ms, 510 ms behind a hub) |

## Logging

BMTI994A logs what it is doing, which helps when something doesn't work:
the version, the display and sound set up, the ROMs found and the files
made from them, the cartridge and disks, devices coming and going, network
status, and TI-99/Sim's own messages. Choose
where it goes with `enable_logging` in `cmdline.txt`:

- **Off** (the default, also when `enable_logging` isn't set): no log.
- **UART**: the serial port, GPIO14 TX and GPIO15 RX at 115200 baud
  (all boards, the Pi 5 too). Needs a USB serial adapter.
- **File**: the serial port, and `bmti994a.log` in the root of the SD
  card. The file starts with what was logged since boot, is written to the
  card every few seconds (and is complete after a crash, a hang or
  switching off), and starts again at boot once it is over 1 MB. Download
  it from the web UI's file manager to send with a bug report. Writing it
  costs a little time on each frame, so switch it off once you have what
  you need.

## Troubleshooting

**"There is no TI-99/4A console ROM"**: copy the console's ROM files to
the `roms` folder (see [ROMS.txt](ROMS.txt)) and reboot. The log (see
Logging) says what BMTI994A found there.

**No speech**: the Speech Synthesizer needs its ROM in `roms` (MAME's
`cd2325a.u2a` and `cd2326a.u2b`, or `spchrom.bin`), and a program that
speaks: TI BASIC can't, Extended BASIC and the speech cartridges (Speech
Editor, Parsec, Alpiner...) can.

**No picture**: uncomment `hdmi_safe=1` in `config.txt`. If that works, your
display doesn't accept 720p at 60 Hz; try another `hdmi_mode`.

**No sound over HDMI**: try `hdmi_drive=2` in `config.txt`, or
`audio_out=hdmi` in `cmdline.txt`.

**Sound breaks up, or the menu's speed line is under 100%**: the Pi can't
keep up. Try a faster Pi, and for the sound alone, raise `audio_buffer_ms`
in `cmdline.txt`, e.g. to 100.

**A program seems stuck loading**: watch the bottom left of the screen.
While the TI uses its disks, a red light and DSK show there.

**TI BASIC doesn't know a command typed in lower case**: TI BASIC wants
its commands in capitals. Press Caps Lock (the TI's Alpha Lock).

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

**The joystick doesn't move**: check *Joysticks* in the menu: most one
player games read joystick 1. (On a real TI, Alpha Lock down stops the
joystick moving up; TI-99/Sim doesn't copy that, so it can stay down.)
