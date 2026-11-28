# Changelog

## 0.1.0 – 2026-11-28

The first BMTRS80: SDLTRS on the Pi, from BMTI994A 0.2.0.

- The TRS-80 Model I, III, 4 and 4P, and SDLTRS's clones, with SDLTRS
  (Codeberg, BSD 2-Clause) built unmodified against BMTRS80's own SDL 1.2
  layer
- The Model 4P on SDLTRS's free boot ROM, with no ROM file: it starts
  LS-DOS 6.3.1 from a disk the user puts on the card
- The Model I, III and 4 from the user's ROMs, as files or as MAME's chips,
  put together into SDLTRS's files when it starts
- Each model starts its own DOS by itself: LDOS 5.3.1 for the Model I,
  III and 4 (in its Model III mode, where most software runs; on the card:
  Roy Soltoff and William Schroeder let anyone redistribute it), LS-DOS
  6.3.1 for the 4P (the user's)
- Each model at its real speed, kept by the Z80's own cycles: a Model 4
  in its Model III mode ran twice as fast, from the start or after a
  reset (SDLTRS kept the 60 Hz timer's wait after switching to 30 Hz),
  and SDLTRS's whole millisecond timer ticks made the Model 4 4% fast
- Disks, Start in BASIC: drive :0 emptied and the TRS-80 started again in
  BASIC; Put the Model's DOS in Drive :0 (`auto_dos`) turns the DOS off
- A Model I, III or 4 with no DOS in drive :0 goes to BASIC (Break is
  held for it as it starts) instead of waiting for a disk: a blank screen
  on the Model I, "Diskette?" on the Model III and 4
- Floppy disks in drives :0 to :3, programs (.cmd), cassettes, ten saved
  states, all from the menu (F12) or the web UI; SDLTRS's own menu (F7)
  for the rest, its settings kept in bmtrs80.t8c
- The menu in the Model 4's characters, green on black; the monitor as it
  is drawn, or green, amber or white
- USB gamepads and GPIO joysticks as the TRS-80's joystick, USB mice as
  SDLTRS's mouse
- Tested in the PC simulator: the Model 4P's boot ROM; LS-DOS 6.3.1 started,
  listing and writing a disk; the Model I's and III's BASIC (with the
  user's MAME ROMs); the menu, settings, saved states, USB sticks and the
  web UI's requests. Run on a Pi 5 8GB and a Pi 4 Model B 4GB by the
  user: the Model I, III, 4 and 4P (LS-DOS on the free boot ROM), LDOS,
  games (Sea Dragon, Eliminator, Zaxxon), Start in BASIC, each at 100% of
  its speed, Wi-Fi and the web UI
