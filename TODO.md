# BMApple3 to-do

## 1. MAME features the user's setup uses (boot.txt)
- [x] CFFA2 CompactFlash card (any slot, two drives, raw images or uncompressed MAME CHDs): BOS lists and starts the programs on `apple3.hd`, writes kept
- [x] ThunderClock Plus (any slot; uPD1990AC with the Pi's time, setting ignored; unit-tested bit by bit; no software in the test set reads it yet, and BOS shows the same date with or without it on MAME too)
- [x] Serial port (6551): serial=printer (printer/serial.txt), tcp:HOST:PORT, listen:PORT (ADTPro's Serial IP client connects; its Apple III client lists the server's folder in the sim)
- [x] Serial: VSD boot disks vs ADTPro 2.1.0's virtual drive: the request reaches ADTPro ("read block 2") and its 522-byte answer comes back, but the driver overruns and asks again, exactly as on MAME (checked through a relay). Try ADTPro 2.0.3, which the user's MAME setup used
- [x] Serial: receive a whole disk with ADTPro's Apple III client (test adtrecv: Business BASIC's disk into a blank .po in .D2, identical byte for byte; BMAPPLE3_ADTPRO=1)
- [ ] Pi: host_tcp_accept() in src/network.cpp is untested on the Pi
- [x] PCPI Applicard (any slot; Z80 = superzazu/z80, MIT, vendored in third_party/z80): `cpmboot.po` starts CP/M 2.2, DIR as on MAME (Z80 IRQ via CTC not emulated, as MAME)
- [x] SOSHDBOOT ROM (`rom=soshdboot.bin`) with the CFFA2: with ALPHA LOCK up at power-on it boots SOS from the hard disk. Rob Justice's `sos_selector_hd.po` (github.com/robjustice/soshdboot, `slot4=cffa2 hd1=...`) reaches the Selector /// menu by frame 270, as in MAME 0.281 (the same picture but the clock's seconds). Needed an empty ATA slave to answer ready, as MAME's does (it timed out 5 s per check before). Pi 5 tested 2026-12-10 with the CFFA in slot 4 (the ROM stops at a Titan in a higher slot, as MAME's does)
- [x] Menu: choose a card for each slot (slots 1-4), saved in bmapple3.cfg (only the CFFA so far)
- [x] Read MAME CHD hard disks directly: version 5 uncompressed (map, GDDD geometry), hunks added at the end on writes as MAME does; compressed / parent CHDs refused with the chdman command (tests hdchd, hdchd2, hdpacked; chdman reads back what was written)

## 2. Emulation gaps
- [x] Save states: ten slots (states/stateN.a3s), menu Save State / Load State, web UI loads .a3s; the whole machine incl. cards (Applicard Z80 + RAM, CFFA, ThunderClock), disk heads; disks by path (flushed first); the state's memory size and cards are put in (ROMs needed). Tests: state (save mid-boot and at BASIC), state1 (SOS boot carries on), state3 (program back), cpmstate (Applicard put in, CP/M carries on). Not tried on a Pi yet
- [x] Mid-frame video mode changes: each visible line drawn as it starts (MAME's scanstart partial updates), unit test mid_frame; the Confidence video screens still identical to MAME (5 checked with tools/mameref)
- [x] Test mode 2 (black-and-white 280-dot graphics) against MAME: the Confidence program's first video test is mode 2 (flags 8), identical pixel for pixel
- [x] Clock chip interrupt: MM58167 status/control (10 Hz, second ... month, comparator) to the second 6522's CA1, as MAME wires it; counters are the host's, looked at each ms (tools/a3run/units.cpp). No software in the test set uses it
- [x] 6522 timer 2 (one-shot; Sandman waits on it)
- [x] 6522 shift register (data-sheet modes, 2 cycles or 2 T2 periods a bit, SR flag after 8)
- [x] Confidence program, Machine Configuration: the E 6522's "shift reg." now passes as on MAME (screen identical). The check sets ACR=$0C (shift in under CB1), reads SR and waits for the SR flag; CB1 is the vertical blank, so 8 frames. Ported MAME's CB1-clocked shifting (modes 0, 3, 7: edge counter from 15/16, in on rising, out on falling); before, CB1 never clocked the SR
- [x] 6522 T2 pulse counting: PB6 of the second 6522 falls as each visible line starts (MAME's scanstart_cb), counted with ACR bit 5 (units.cpp)
- [x] Diagnostics keyboard test: all keys tick off except '@' and SPACE, the same on MAME
- [x] CPU timing in 2 MHz mode with video on vs MAME: the diagnostics' DAC tone is 840 Hz here, 701 on MAME (20% fast), while its bell sounds match (144/162 Hz). Checked against Apple's Level 2 Service Reference Manual and Patrick Schaefer's PROM dumps (2026-12-10): the real gearshift (PROM 342-0046, sheet 10, scan ROM 341-0030) slows only RAM accesses while DSPLY (screen drawn or memory refresh) and always runs the VIAs/ACIA/clock at 1 MHz. Modelled as the option timing=documented (hardware-documented timing; not cycle-exact): same tones (839 Hz, 144/162), all tests pass with it; Sandman runs 1.6% fewer cycles. So MAME's 701 Hz is likely its scheduler's (as guessed before), and BMApple3's default stays MAME's model. Not compared with a real Apple III. Sandman's demo is ~300 frames late vs MAME either way
- [x] Apple II emulation's lo-res and mixed (4 text lines) modes, as the video mode ROM 342-0032 has them when VIA E PA6 (AIISW*) is low (2026-12-10): TEXT is always 40-column text; else hi-res or lo-res, with MIX the bottom four lines text. MAME draws 40-column text / 80-column or super hi-res there instead. Test a2emu (Apple's emulation disk, then DOS 3.3's GR, full-screen lo-res and HGR). Native mode unchanged
- [x] PROM 342-0043's RDY wait (2026-12-10, traced in the manual's wire list): IOSYNC is the 6502's SYNC (U65-7 to U174-3); PRDY (U174-13) drives RDY low through the open-collector 74LS05 U164 (pin 8, U65-2); ABK4 is QD of the LS399 bank latch U10 (D1 = ground on the bank register side, D2 = +5 V on the data bus side, so 1 while an X-byte's bank is latched). U10 is clocked (CLKBK, LS51 U136) by SYNC * Q3* (Q3 the 2 MHz clock) or an X-byte read, and selected by S399 * DA7. So in 2 MHz mode the opcode fetch after an extended access is run twice, the latch letting go in the first. Modelled in timing=documented as one repeated bus cycle (with its own video wait). The exact Q3 phase within the 2 MHz cycle isn't modelled
- [x] Joystick: Sandman reads joystick port A (X and Y); the gamepad moves its player as the arrow keys do (test sandjoy). The chosen joystick now drives both ports A and B. Not compared with MAME (its analog inputs aren't scriptable easily; the code is a straight port). Apple's own joystick test is a factory 'final test' needing a loopback plug, not on the dealer menu
- [x] Confidence and diagnostics disks: dealer diagnostics ROM and RAM (5V) tests pass; MAKE TEST DISKS works (as on MAME); DISK test passes (0 or 1 external drives, 0 errors, read/write); VIDEO passes, all its pages identical to MAME (bar the flashing line's phase); SOUND runs (see timing below); KEYBOARD runs (same as MAME); Confidence: Machine Configuration as on MAME but for one item (below); memory test passes (pass 2 at the same frame as MAME); disk tests: makes the external test diskette, Seek/Read/Write/Align pass on .D1/.D2 (same as MAME), disk switch detected (MAME's drive never shows the write-protect sensor change, so MAME waits there); all 10 video test screens identical to MAME (at RGB565)
- [x] Disks written in formats a .dsk can't hold (the test disk, copy protection): saved as a .woz beside the .dsk, which the drive then uses

## 3. Other MAME cards (lower priority)
- [x] Apple II Mouse Card (68705 MCU written fresh from MAME's m6805; minimal 6821): its firmware's calls read the mouse moving and its button (units). No Apple III software found that uses it
- [x] Focus Drive IDE: its firmware answers "no device" ($28) to every call, exactly as on MAME (units); no Apple III driver for it found
- [x] CMS SCSI II (NCR5380 + SCSI hard disk from MAME's nscsi_hd): its firmware reads and writes blocks (units); on MAME its read call runs away on the Apple III. No SOS driver tried
- [x] Mockingboard: two 6522s + two AY-3-8910s, mixed into the sound (units: tone, registers, timer IRQ). No Apple III Mockingboard software tried
- [x] Titan /// Plus II: its startup disk's menus match MAME's pixel for pixel; //e emulation is a black screen, as on MAME (test titan). Cause (traced 2026-12-09, Pi 5 too): that disk is for the Titan /// Plus //e card; its //e firmware sets INTCXROM ($C007) and jumps to $C100, which neither card model has. MAME 0.289 still has only the Plus II. Apple's Apple II emulation disk boots DOS 3.3 with the card in slot 4 (sim).
- [x] Microsoft SoftCard /// (Z80): CP/M 2.20 boots, DIR as on MAME, screens identical at 620 and 660 frames (test softcard)
- [x] Grafex-32 (µPD7220 written fresh from MAME's upd7220): the picture of a command sequence (lines, arcs, rectangle, dots, graphics character, the four write modes) and RDAT/CURD identical to MAME's (units); F10 shows its screen. No software exists for it (MAME says so)
- [x] On the Pi 5 (2026-12-09): Mockingboard, Grafex (F10), Titan menu and SoftCard /// CP/M with the CFFA hard disk, all at 100%
- [ ] Focus Drive, CMS SCSI II and Mouse Card: tried only in the PC simulator

## 4. Pi kernels
- [x] Check out circle-stdlib (git --reference to BMTRS80's), build all five kernels; build_sdcard.sh passes; tests run on a 128K stack like a Circle core
- [x] Hostsim slow-Pi check (2026-12-04, BMAPPLE3_SIM_WORK_US, Sandman with sound): 100% up to 16 ms of work a frame; 17 ms 97%, 20 ms 83% with the sound stretched but unbroken; 25 ms 66% and 35 ms 47% underrun constantly. Work per frame on an M3 Pro: 0.27 ms (SOS/BASIC), 0.40 ms with Mockingboard + Mouse + Grafex. Guess (not measured on those Pis): Pi 4 ~4 ms, Pi 3 / Zero 2 W ~8-10 ms, Pi 2 ~15 ms (close to the edge), Pi Zero / Zero W ~30 ms (about half speed, broken sound)
- [x] Pi 5 8GB: runs at 100% (2026-12-01, after the 128K-stack fix); sound fixed to MAME's levels (user: works); disk saves retried every second (GSSquared return-value bug, fixed)
- [x] Pi 4 (2026-12-12, Pi 4 Model B 4GB): Apple II emulation (DOS 3.3, lo-res), Sandman, all four cards configured, 100% speed; user: "everything worked great"

## 5. Front end and docs
- [x] Menu font: kept xtrs's TRS-80 character set, credited (licenses/sdltrs.txt, trimmed to SDLTRS's and xtrs's notices; THIRD_PARTY.md)
- [x] roms/README.txt: apple3.rom, cffa20ee02.bin (a2cffa02.zip), thunderclock plus rom.bin (a2thunpl.zip), applicard-v9.bin (a2aplcrd.zip)
- [x] licenses folder: MAME BSD-3, GSSquared GPL-3, superzazu z80 MIT
- [x] THIRD_PARTY.md: MAME's driver, GSSquared, z80, the font, BMTRS80
- [x] Docs rewritten for the Apple III: README, USER_GUIDE (with how close it is to MAME), INSTALLATION, BUILDING, SIMULATOR, UPDATING (following MAME, tools/mameref), PI4; live.sh sets up an Apple III card; TRS-80 leftovers in comments gone
- [x] build_sdcard.sh and check_release_files.sh: Apple III folders, licences (MAME BSD-3, GSSquared GPL-3), no Apple ROMs or SOS disks
- [x] Web UI: remove the .t8c mention; start .dsk/.po/.woz files
- [x] Web UI theme for the Apple III (Apple rainbow colour bar)
- [x] CHANGELOG and VERSION for 0.1.0, Tested section (Pi 5)
- [x] Machine > Boot ROM: apple3.rom or soshdboot.bin, saved as rom= (49a3092; Pi 5 tested with SOSHDBOOT)
- [x] Simulator tests soshd and soshdmenu: SOSHDBOOT boots Rob Justice's sos_selector_hd.po (fetched at a fixed commit, SHA-256 checked) to Selector /// by frame 400, from rom= and from the menu's Boot ROM choice (112 tests)
- [x] 0.1.1 (Boot ROM menu, empty hard disk drive): see section 6

## 6. Release (only when the user asks)
- [x] Delete the inherited tag v0.1.0
- [x] Commit, create jhonnaker1/bmapple3, CI green, release 0.1.0 with an honest Tested section (v0.1.0, 2026-12-09)
- [x] Release 0.1.1 (b5036f8, 2026-12-10): Boot ROM menu, SOSHDBOOT hard-disk boot, empty hard disk drive fix; zip checked (0.1.1 kernels, no ROMs or disks); Tested: Pi 5 (SOSHDBOOT by rom=) and the simulator (the menu choice)
- [ ] After a Pi 4 test (or the Boot ROM menu choice tried on a Pi), update the 0.1.1 notes' Tested section in the user's words
- [x] Release 0.2.0 (2026-12-12): Apple II emulation lo-res and mixed modes, timing=documented, unknown-opcode log limit; Tested: Pi 5 and Pi 4 (emulation disk, DOS 3.3, lo-res, Sandman) + simulator
- [x] Release 0.2.1: not released by itself, part of 0.3.0 (fixes only; in the source since 2026-12-24): Wi-Fi key, failed disk saves, WOZ read timing, DOS 3.2 INIT's write-protect read, 5:4 displays, three picture buffers, gpu_mem, state dates, exFAT, 11 Circle/newlib patches
- [x] Release 0.3.0 (2026-12-25; in the source since 2026-12-24, on top of 0.2.1): profiles, screen captures, disks changed from the web UI, the updater, Video > Mode, Sync Time Now. One session on a Pi 5 before it
- [ ] 0.3.0 on a Pi, still to try: the Pi 4; a `.woz` saved; a file saved to a hard disk (the log's `card:` lines then tell whether its writes need gathering, as in BMNeXT); Video > Mode, profiles, disks from the web UI, saved states and their dates, and an update from a test zip (build_test_update.sh). Composite video needs a display with an RCA input

## 7. Desktop app (macOS, Windows, Linux; src/desktop, SDL3)
- [x] Step 1, macOS: host_sdl.c + CMake; Sandman at 100%, keyboard, F12 menu, clean quit (0f6b3c3)
- [x] Step 2: Windows via MinGW-w64 (static .exe, Windows' DLLs only; Sandman at 100% under Wine 11, same frame buffer as the Mac build); vsync on by default (Wine's window tore without it); CI builds macOS (universal), Windows and Linux x64 (7231113)
- [x] Step 3: desktop menu, MAME zips unpacked (miniz), first-run ROM prompt, Open dialog for disks, icon, .dmg / .zip / .tar.gz with README.txt (1c89c91)
- [x] Pre-release Desktop Preview 1 (tag desktop-preview-1 on 1c89c91, 2026-12-09); README.txt Gatekeeper wording fixed after it (5481f44)
- [ ] Step 4, Windows: run on real Windows (Open dialog, ROM prompt, sound, speed, SmartScreen)
- [ ] Step 4, Linux: run with a display (X11 and Wayland, sound)
- [ ] Mac: sound by ear, gamepads, Mouse card, an Intel Mac
- [x] Linux AppImage: desktop.yml on Ubuntu 22.04 with appimagetool 1.9.1 (1cbdca8); starts headless in CI; the binary needs glibc 2.34; not yet run on a Linux desktop
- [ ] Optional: sign and notarize the Mac app (needs an Apple Developer ID)
- [ ] A desktop release (not a pre-release) once Windows and Linux have been run, with an honest Tested section
