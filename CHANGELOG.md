# Changelog

## 0.3.0 – 2026-12-25

With the fixes of 0.2.1 below. Most of these features come from BMTRS80
0.2.0, BMAmiga, BMA800XL and BMC64.

- Profiles: more than one Apple III on the card, each with its own memory,
  cards, boot ROM, disks, serial port, joystick and monitor (F12, Profiles,
  and the web UI)
- Screen captures: Shift+F12 saves the Apple III's picture as a PNG file in
  `screencaptures`; the web UI takes, shows and downloads them
- The web UI puts a floppy disk in a drive, or takes it out, while the Apple
  III runs, and shows what is in each drive
- BMApple3 updates itself from a release zip, uploaded on the web UI's
  Update page or copied to the card as `bmapple3-update.zip`. It asks first,
  keeps the files you changed and backs up the ones it replaces (see
  `docs/UPDATER.md`). To get from an earlier version to this one, copy its
  files to the card by hand, `config.txt` and `video.txt` too
- *Video*, *Mode* sets the display's mode: 720p, 1080p or composite video.
  It is kept in the new `video.txt`, which `config.txt` includes
- *Network*, *Sync Time Now* shows when the clock was set and sets it again
- A disk image that can't be used no longer empties the drive: the disk that
  was in it stays
- A `.woz` is saved as a new file which then takes the old one's place: a
  power cut or a full card during a save could lose the whole disk. The card
  needs room for a second copy (about 250K) while it is saved
- A `.dsk`, `.do` or `.po` is saved in one write instead of 35, so the Apple
  III waits less for the card
- The log has a `card:` line for every 10 seconds in which the card or a USB
  stick was used: the reads and writes, the time they took and the Apple
  III's lowest speed (from BMAtariST)

Tested:

- On a Pi 5 (8 GB), one session at 100% speed: starting with the Titan,
  Mockingboard, SoftCard and CFFA cards and a SOS hard disk, 1080p HDMI,
  Wi-Fi, changing floppies, a screen capture, and the diagnostics' disk test,
  whose changes were saved to its `.dsk`
- In the PC simulator (197 checks, all of them also with
  `timing=documented`); the updater also with the real 0.1.0 and 0.2.0 zips
- In the simulator or on a PC only: profiles, changing disks from the web UI,
  the updater, *Video*, *Mode*, saving a `.woz`, and most of 0.2.1's fixes
- Not tried: this version on a Pi 4, 3, 2 or Zero, and composite video

## 0.2.1 – not released by itself

These are part of 0.3.0. Fixes, many of them from BMTRS80 0.2.0, BMAdam and GSSquared.

- Changing a Wi-Fi setting in the menu no longer spoils a Wi-Fi key of 64
  hex digits (as `wpa_passphrase` writes it), or a password with a `"` in it
- A save to a disk image that fails, on a full SD card say, is no longer
  taken for done: the changes stay in memory and are saved with the
  next write to the disk
- WOZ and other disk images are read at the bit rate they give (4 µs a bit
  as a rule); it was about 2% fast
- The write-protect sensor can be read by the access that ends write mode,
  as DOS 3.2's `INIT` does (as in MAME since acb5d3fc)
- The picture keeps its shape on displays narrower than 16:10, such as
  1280x1024 ones; it was squashed
- Pi 4 and 5: three picture buffers instead of two, so a frame that is a
  little late no longer takes the time of two
- Pi 4: composite video (`enable_tvout`) uses the firmware's display driver
- Pi Zero, 2 and 3: 128 MB of GPU memory, which the CRT effect needs at 1080p
- Saved states show their dates in the menu; they were from 1970
- USB sticks can be formatted with exFAT, as those over 32 GB are sold
- Folders with many files are listed faster: directory sectors are cached
- Fixes from Circle and circle-newlib (see `src/patches/README.md`): the
  Ethernet of newer Pi 5 boards, keyboards and gamepads behind a USB hub on
  the Pi Zero, 2 and 3, USB devices unplugged at the wrong moment, a timer
  that could stop, HDMI sound after a late interrupt

Tested: with 0.3.0, above.

## 0.2.0 – 2026-12-12

- The 6522's shift register can be clocked by CB1, as in MAME (on the
  second 6522, by the vertical blank): the Confidence program's check of
  its shift register now passes, and its Machine Configuration screen is
  the same as MAME's pixel for pixel
- New option `timing=documented` (hardware-documented timing): the 6502's
  speed as Apple's timing logic sets it (Level 2 Service Reference Manual,
  1982: schematic sheet 10, timing PROM 342-0046, video scan ROM
  341-0030), instead of MAME's: in 2 MHz mode only RAM accesses wait for
  the video and the memory refresh; the 6522s, the 6551 and the clock chip
  run at 1 MHz (simplified; not cycle-exact). `timing=mame`, as before, is
  the default. With it the diagnostics' sound test gives the same tones as
  without (840 Hz DAC tone, 144/162 Hz bells), which suggests MAME's
  701 Hz is the one that is off
- Apple II emulation shows lo-res graphics (Applesoft's GR) and the mixed
  modes (graphics with four text lines at the bottom), as the Apple III's
  video mode ROM 342-0032 has them; before, as on MAME, these were drawn
  as text, 80-column text or super hi-res. Native Apple III modes are as
  before
- `timing=documented` also has the status PROM 342-0043's wait state, as
  traced through the manual's wire list: in 2 MHz mode the opcode fetch
  after an extended indirect access is run twice, while the bank latch
  goes back to the bank register
- A program that runs off into data (an Apple II disk booted on the Apple
  III without Apple's emulation disk, say) no longer stalls the emulator:
  only the first 8 unknown opcodes are logged. Before, each went to the
  SD card's log, and the menu showed 0% speed
- PC simulator: BMAPPLE3_TEST_OPTS adds options to every test (e.g.
  `timing=documented`); the quit line gives the CPU cycles run
- Tested: on a Pi 5 and a Pi 4 (Apple's Apple II emulation disk, then
  DOS 3.3 and Applesoft's lo-res; Sandman; 100% speed), and
  in the PC simulator (123 tests, all of them also with
  `timing=documented`). `timing=documented` was tried in the simulator
  only

## 0.1.1 – 2026-12-10

The repository now also holds a desktop version of BMApple3 for macOS,
Windows and Linux (src/desktop), published separately as Desktop Preview 1;
it isn't part of this release, which is the Pi's.

- *Machine*, *Boot ROM* chooses the boot ROM: the Apple III's own or Rob
  Justice's SOSHDBOOT, which starts SOS from a hard disk
- An empty second drive on a hard disk card answers as MAME's does: the
  CFFA firmware no longer waits out its 5 second time-out for it, which kept
  the screen black for about 20 seconds before SOS started from the disk
- SOSHDBOOT stops at a Titan /// Plus II card in a higher slot than the
  hard disk card, as in MAME: the user guide says so
- Tested: on a Pi 5 (SOSHDBOOT starts Rob Justice's `sos_selector_hd.po` to
  Selector /// with the CFFA card in slot 4 and the Titan, Mockingboard and
  SoftCard in slots 1 to 3) and in the PC simulator (Selector /// as in
  MAME 0.281). The Boot ROM menu choice itself was tried in the simulator (two new
  simulator tests boot that disk, from `rom=` and from the menu)

## 0.1.0 – 2026-12-09

The first BMApple3: an Apple III on the Pi, from BMTRS80 0.1.0. There is no
standalone Apple III emulator to wrap, so BMApple3 has its own core
(src/apple3): MAME's Apple /// driver (BSD 3-Clause, Nathan Woods and R.
Belmont) ported onto GSSquared's 6502 and floppy disk code (GPL 3, Jawaid
Bazyar).

- The Apple III with 128, 256 or 512K: banked memory, the 6502's extended
  indirect addressing and movable zero page, the two 6522s, the 6551, the
  MM58167 clock, the keyboard (AY-3600), the bell and the 6-bit DAC
- All six video modes (40 and 80 column text in SOS's character set, and
  the 280, 560 and 140 dot graphics), drawn as MAME draws them, a line at
  a time, so a mode changed partway down the screen shows there
- The clock chip's interrupts (to the second 6522) and the 6522's timer 2
  counting the screen's lines, as MAME has them
- The built-in drive (.D1) and three external ones (.D2 to .D4): 140K
  images (.dsk, .do, .po; a .dsk's sector order told by its contents) and
  .woz, written back to the image when the drive stops
- The slots: the CFFA 2.0 CompactFlash card (two hard disks: raw images or
  MAME's uncompressed .chd, read and written in place),
  the ThunderClock Plus, PCPI's Applicard (CP/M on a Z80: superzazu's, MIT),
  from the menu or slot1= to slot4=
- MAME's other Apple III cards: the Focus Drive (IDE) and CMS SCSI II hard
  disk cards, the Titan /// Plus II (Apple II
  emulation; not the //e card, so the IIe startup disk's //e mode stays
  black, as on MAME), Microsoft's SoftCard ///
  (CP/M), the Mockingboard (two AY-3-8910s, written fresh), the Apple II
  Mouse Card (its 68705, written fresh) and the Grafex-32 (a uPD7220,
  written fresh; F10 shows its screen)
- The serial port: to a file (serial=printer), to a TCP server
  (tcp:HOST:PORT) or waiting for one (listen:PORT, for ADTPro: its Apple
  III client receives whole disks)
- Saved states: ten slots in the menu (states/), the whole machine with
  its cards; the web UI loads them too
- The user's ROMs: apple3.rom and the cards', from MAME's sets (roms/README.txt);
  Rob Justice's SOSHDBOOT (rom=soshdboot.bin) reaches the CFFA card
- F11 is RESET (Ctrl-F11 CTRL-RESET); Caps Lock is ALPHA LOCK; the Alt
  keys are Open and Solid Apple; a gamepad or GPIO joystick is the
  joystick, in both ports (A and B)
- A disk written in a format a .dsk can't hold (a test disk, copy
  protection) is saved as a .woz beside it
- PC simulator tests: the boot ROM, SOS, Business BASIC, BOS, the system
  demonstrations, System Utilities (.dsk and .woz), writing to floppy and
  hard disks, CP/M, the serial port, games (Chomp, Sandman with the
  joystick, Tic-Tac-Toe), Apple's dealer diagnostics (ROM, RAM, disk,
  video, keyboard, making test disks) and Confidence program (machine
  configuration, memory, disk and video tests); screens checked against
  MAME's, pixel for pixel; saved states (SOS loading, BASIC, CP/M)
- Known differences from MAME: the diagnostics' DAC tone plays about 20%
  higher; the Confidence program's check of the second 6522's shift
  register fails (docs/USER_GUIDE.md, How close it is to a real Apple III)

### Tested

- Raspberry Pi 5 (8 GB): SOS, Business BASIC, games and Apple's
  diagnostics at full speed, with sound; disks changed; Wi-Fi,
  the web UI and the menu; with the CFFA's hard disk, the Mockingboard,
  the Grafex (F10 switches screens), the Titan's startup menu and the
  SoftCard ///'s CP/M in the slots, still at full speed
- In the PC simulator only so far: saved states, MAME .chd hard disks, and
  the Focus Drive, CMS SCSI II and Mouse cards. For the cards added from
  MAME after the CFFA, ThunderClock and Applicard, against MAME 0.281: the
  Titan's menus and the SoftCard's CP/M screens are identical; the
  Grafex's picture of a test sequence is identical dot for dot; the Mouse
  Card's firmware reads the mouse; the CMS SCSI firmware reads and writes
  blocks (on MAME it runs away on the Apple III); the Focus Drive's says
  "no device", as on MAME. No Apple III software for the Mockingboard,
  mouse, Focus Drive, CMS card or Grafex has been tried.
- Not yet tried: the Pi 4, Pi 3, Pi 2 and Pi Zero; the serial port's
  listen:PORT (ADTPro) on a Pi

## Earlier

BMApple3 started from BMTRS80 0.1.0, which came from BMTI994A and the rest
of the family (BMAtariST, BMApple2, BMCoco, BMA800XL, BMC64): their
history is in git.
