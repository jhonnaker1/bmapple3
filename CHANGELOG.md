# Changelog

## 0.2.0 – 2026-11-25

BMA800XL 1.4.3 to 1.4.7, through BMAtariST, and from BMNeXT and BMAmiga.

- USB sticks (FAT, up to three): while one is in, it is the folder USB:
  (USB2:, USB3:) in the card's top folder in the menu's file browser, for
  cartridges and disk images on it. Pulling a stick out takes its disks
  out of their drives; bmti994a.cfg keeps them for the next boot. The web
  UI shows the sticks under Files too, and starts files on them
- Pi 5: the fan (the Active Cooler or a case fan) is run as Raspberry Pi
  OS runs it; it stayed off before. The power button is handled with it
- Web UI: works in Safari (idle connections are kept open until a request
  arrives), uploads about five times faster and no more "upload
  truncated", the file view sorts by name, size or date
- Pi 4 and 5: a sound buffer shorter than 32 ms (Pi 4) or 40 ms (Pi 5) is
  raised to that, as their HDMI sound takes whole blocks
  (`audio_buffer_ms`, 60 ms by default, was already above it)
- Pi 5: runs at its full clock (2.4 GHz) instead of 1.5 GHz, as the
  other boards already did; the fan above keeps it cool
- Pi 5: HDMI sound at the right pitch when the display mode the firmware
  set is kept (`video_driver=hvs`)
- The network and the web UI get at least 1 ms each frame on the Pi 4
  and 5 (`task_time_us`, from BMAmiga)
- Circle's FatFs and circle-newlib patched for fast seeks in big files and
  64-bit file positions (from BMNeXT)
- The frame sharing test falls back where ThreadSanitizer can't run (a
  Compute Module 5's kernel)
- GitHub CI builds each board in parallel, after the PC tests
- Licence notices: files from BMA800XL and BMC64 carry their full notices
- Simulator tests for the USB sticks and the shortest sound buffer; the
  display mode test uses the TI's 59.94 Hz

## 0.1.0 – 2026-10-21

The first BMTI994A: BMAtariST (itself from BMApple2, BMCoco, BMA800XL and
BMC64), with Hatari replaced by TI-99/Sim 0.16.0 by Marc Rousseau.

- Emulates the TI-99/4A with TI-99/Sim's core, run a frame (a TMS9918A
  retrace) at a time: an American TI at 59.94 Hz or a European one at 50 Hz
- The TI's ROMs are the user's, in the card's roms folder: MAME's sets
  (ti99_4a, ti99_fdc, ti99_speech), the older dumps or TI-99/Sim's .ctg
  files; the .ctg files TI-99/Sim needs are made on the Pi, and any .dat
  recipe too
- Cartridges as .ctg files, or as ROM files (name-C.bin, -D, -G, -8, -9),
  made into .ctg files when first used
- The Disk Controller with DSK1 to DSK3, written back to the card two
  seconds after the TI stops using its disks
- The Speech Synthesizer, and the sound chip made in step with the CPU
  (each change at the right sample), with the family's rate matching
- The TMS9918A's picture drawn each frame in all its modes, with sprites
  (and the four a line limit, which can be switched off), a border in the
  backdrop colour, and four choices of colours
- A US layout PC keyboard as the TI's: Fctn on Alt, Alpha Lock on Caps
  Lock, symbols typed the TI's way, F1 to F10 as Fctn and a digit
- USB gamepads, GPIO joysticks or the arrow keys as the TI's two joysticks
- Saved states (TI-99/Sim's memory images), four slots
- A menu (F12) in the style of the TI's screens, with a TI-style font of
  its own (small capitals for lower case)
- The web UI starts cartridges and disk images; a TI-99/4A theme
- The PC simulator runs a stand-in console ROM in its tests, and with the
  TI's own ROMs boots TI BASIC, runs typed programs and saves and loads
  them on a disk image; it runs live in a browser
