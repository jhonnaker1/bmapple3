# Changelog

## 0.1.0 – unreleased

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
