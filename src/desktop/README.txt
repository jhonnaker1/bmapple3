BMApple3 - an Apple III emulator for macOS, Windows and Linux
=============================================================

https://github.com/jhonnaker1/bmapple3

Apple's boot ROM can't come with BMApple3. The first time it starts it
asks for it: choose MAME's apple3.zip (or apple3.rom, 4096 bytes). It is
copied to the BMApple3 folder in your Documents folder, which is
BMApple3's "SD card":

  roms/       ROMs (MAME's zips put here are unpacked: apple3.zip,
              a2cffa02.zip for the CFFA card, ...)
  disks/      floppy disk images (.dsk, .po, .woz, .nib)
  harddisks/  hard disk images for the CFFA card
  states/     saved states
  profiles/   your profiles (F12, Profiles)
  screencaptures/  screen captures (Shift+F12)
  bmapple3.cfg  settings

F12 opens the menu (disks, cards, saved states, profiles, joystick,
video, sound). Shift+F12 saves a screen capture.
Drop a disk image on the window to start the Apple III from it.
F11 (or Alt+Enter, Cmd+Enter on a Mac) switches to full screen.

Settings can also be given when starting it, as name=value, for example
root=FOLDER to use another folder as the card.

macOS: the app isn't signed by Apple. The first time, open it, then
allow it in System Settings, Privacy & Security ("Open Anyway").
Windows: SmartScreen may warn about an unknown app; choose More info,
Run anyway.
Linux: the .AppImage is one file: make it executable (chmod +x, or the
file's Properties) and run it. It needs glibc 2.35 or newer (Ubuntu
22.04, Debian 12, Fedora 36 and later).

BMApple3 is free software under the GNU General Public License version 3
(LICENSE). It includes MAME's Apple /// driver (BSD 3-Clause), GSSquared
(GPL 3), superzazu's Z80 (MIT), SDL 3 (zlib), zlib and miniz (MIT).
