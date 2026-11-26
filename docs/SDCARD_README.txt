BMTI994A - bare metal TI-99/4A emulator for the Raspberry Pi
============================================================

Copy everything here to the root of a FAT32 SD card and boot a Raspberry
Pi from it (Pi 5, 500, 4, 400, 3, Zero 2 W, 2, Zero), with a USB keyboard
(and a gamepad if you like) connected.

The TI's ROMs: Texas Instruments' are copyrighted, so they are not
included. Copy yours into the roms folder (see roms/README.txt): MAME's
ti99_4a set, unzipped, for the console; ti99_fdc for disks and ti99_speech
for speech if you want them. BMTI994A makes what it needs from them when
it starts. The TI's title screen comes up: press a key, then 1 for TI
BASIC.

Cartridges: press F12, Cartridge, Insert a Cartridge, and choose one
(TI-99/Sim's .ctg, or ROM files such as name-C.bin and name-G.bin; the
cartridges folder is there for them). The TI starts again with it.

Disks (with the Disk Controller's ROM): F12, Disks, DSK1, Insert a Disk,
and choose an image (.dsk, .hfe). Disks the TI writes to are written back
to the card.

USB sticks (FAT, up to three): while one is in, it is the folder USB: in
the card's top folder in the menu's file browser.

  F12        BMTI994A's menu       Alt          Fctn
  Caps Lock  Alpha Lock            Arrow keys   the cursor (Fctn E S D X)
  F1 to F9   Fctn 1 to 9           F10          Fctn = (QUIT)
  Esc        Fctn 9 (BACK)         Delete       Fctn 1 (DEL)

Gamepads are the joysticks: stick or D-pad to move, A or B to fire, X
Space, Y Enter, Home (or Select+Start) for the menu.

Saved states: F12, Save State and Load State (in the snapshots folder).

Networking: choose Ethernet or Wi-Fi under Network in the menu (or add
network=ethernet or network=wifi to cmdline.txt), then open the address
shown on screen in a browser to manage the files on this card and start
cartridges and disks.

No need to shut down: just switch it off.

Licences: BMTI994A is under the GPL version 3 (LICENSE.txt); the licenses
folder has the notices for other projects' code it includes (TI-99/Sim
and the rest), and the firmware folder the Raspberry Pi and Wi-Fi
firmware's licences.

Options are in cmdline.txt; see docs/USER_GUIDE.md in BMTI994A's source
for all of them: https://github.com/jhonnaker1/bmti994a
