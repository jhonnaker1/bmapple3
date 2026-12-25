BMApple3 - bare metal Apple III emulator for the Raspberry Pi
=============================================================

Copy everything here to the root of a FAT32 SD card and boot a Raspberry
Pi from it (Pi 5, 500, 4, 400, 3, Zero 2 W, 2, Zero), with a USB keyboard
(and a gamepad if you like) connected.

The ROM: the Apple III starts from Apple's 4K boot ROM, which is
copyrighted, so it is not included. Copy apple3.rom (in MAME's apple3.zip)
into the roms folder; see roms/README.txt, which also lists the ROMs of the
cards for the slots.

Disks: SOS and the Apple III's software are Apple's and others': copy
your disk images (140K .dsk, .do, .po, or .woz) into the disks folder.
F12, Disks, the built-in drive (.D1) or .D2 to .D4, Insert a Disk; the
Apple III starts from the disk in .D1 (F12, Disks, Start from the Disk in
.D1, or switch it off and on). With no disk it says RETRY.

Hard disks: the CFFA 2.0 CompactFlash card (its ROM in roms) with raw
images of 512-byte sectors in the harddisks folder: F12, Disks, Hard Disk
1. A MAME .chd is made one with: chdman extracthd -i x.chd -o x.hdv

The slots: F12, Machine, Slot 1 to 4: the CFFA card, the ThunderClock Plus
or PCPI's Applicard (CP/M on its Z80), each with its ROM in roms; also
the Focus Drive, CMS SCSI II, Titan /// Plus II, SoftCard ///,
Mockingboard, Mouse Card and Grafex-32 (F10 shows its screen).

The serial port: serial= in bmapple3.cfg (F12, Machine, Serial Port):
printer (printer/serial.txt), tcp:HOST:PORT (connect to a server) or
listen:PORT (wait for one: ADTPro's Serial IP connects to it).

  F12          BMApple3's menu
  F11          RESET                  Ctrl+F11     CTRL-RESET
  Caps Lock    ALPHA LOCK (on to start with)
  Left Alt     Open Apple             Right Alt    Solid Apple
  Shift+F12    save a screen capture (in the screencaptures folder)

Gamepads are the joystick: stick or D-pad to move, A and B its buttons,
Home (or Select+Start) for the menu.

USB sticks (FAT32 or exFAT, up to three): while one is in, it is the folder USB: in
the card's top folder in the menu's file browser.

Networking: choose Ethernet or Wi-Fi under Network in the menu (or add
network=ethernet or network=wifi to cmdline.txt), then open the address
shown on screen in a browser to manage the files on this card, start
disks, and change them while the Apple III runs.

Profiles: F12, Profiles, keeps more than one Apple III, each with its own
memory, cards and disks.

To update BMApple3, copy a new release's zip here as bmapple3-update.zip and
start BMApple3, or use the web UI's Update page.

No need to shut down: just switch it off (disk writes go to the card once
the drive stops).

Licences: BMApple3 is under the GPL version 3 (LICENSE.txt); the licenses
folder has the notices for other projects' code it includes (MAME's Apple
/// driver, GSSquared, the Z80 emulator and the rest), and the firmware
folder the Raspberry Pi and Wi-Fi firmware's licences.

Options are in cmdline.txt and bmapple3.cfg; see docs/USER_GUIDE.md in
BMApple3's source for all of them: https://github.com/jhonnaker1/bmapple3
