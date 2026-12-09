# Updating the Apple III core and Circle

BMApple3's Apple III (`src/apple3/`) is its own code: a port of MAME's
Apple /// driver onto GSSquared's 6502 and floppy disk code. Neither is a
submodule: the MAME driver was translated, and the GSSquared and Z80 files
BMApple3 uses are copied into `third_party/`.

## MAME's Apple /// driver

`src/apple3/apple3.cpp` follows MAME 0.281's `src/mame/apple/apple3.cpp`,
`apple3_m.cpp`, `apple3_v.cpp` and `apple3.h`, keeping their structure and
names where it can (`c0xx_r`, `update_memory`, the video mode functions),
so a later MAME change can be found and carried over by hand:

1. Diff MAME's driver files between 0.281 and the new version (`git diff
   mame0281 mameNNNN -- src/mame/apple/apple3*` in a MAME checkout), and
   its devices BMApple3 follows: `src/devices/machine/wozfdc.cpp`,
   `6522via.cpp`, `mos6551.cpp`, and the cards in `src/devices/bus/a2bus/`
   (`a2cffa.cpp`, `a2thunderclock.cpp`, `pcpi.cpp`).
2. Make the same change in `src/apple3/` (`apple3.cpp`, `a3disk.cpp`,
   `via6522.cpp`, `a3acia.cpp`, `a3card.cpp`).
3. Run the tests (below), and check the screens against the new MAME.

MAME is the reference for how BMApple3 behaves. `tools/mameref/` has what
the checks against it use: `seq.lua`, a MAME script that presses keys and
saves snapshots at given frames, as the simulator's scripts do, and
`compare.py`, which compares a MAME snapshot with a simulator screenshot
pixel for pixel. For example, the Confidence program's first video test:

```
SEQ="2400:ret 3600:esc 3800:down 3840:down 3880:down 3900:ret 4500:ret" \
SNAPS=5200 END=5201 mame apple3 -window -nothrottle -skip_gameinfo \
    -sound none -flop1 Apple3Confidence.dsk -snapshot_directory snap \
    -autoboot_script tools/mameref/seq.lua
python3 tools/mameref/compare.py snap/apple3/0000.png shot.ppm
```

with `shot.ppm` from the simulator at frame 5200 after the same keys. Use
a MAME whose ROM set matches your `apple3.zip`: a newer MAME that expects
another dump of `apple3.rom` stops at a warning before it starts, and the
key presses then land at the wrong time.

## GSSquared

`third_party/gssquared/` has the GSSquared files BMApple3 builds (the
6502, the WOZ and disk image code), from the commit named in its
`README.BMApple3.md`, which also lists BMApple3's changes to them (marked
"BMApple3" in the source). `src/apple3/shim/` stands in for the parts of
GSSquared those files include (`cpu.hpp`, `NClock.hpp`, `gs2.hpp`), and
`src/apple3/a3disk.cpp` adapts its Disk II drive and controller.

To move to a newer GSSquared, copy the same files from it, apply the
changes listed in `README.BMApple3.md` again, build (a change in what they
include shows up in the shim), and update the commit there and in
`docs/THIRD_PARTY.md`.

## z80

`third_party/z80/` is superzazu's Z80, unchanged, from the commit in its
`README.BMApple3.md`. Copy the new `z80.c` and `z80.h`, and update the
commit there and in `docs/THIRD_PARTY.md`.

## Testing

Test on the PC first: `tools/hostsim/run_tests.sh` (with `BMAPPLE3_ROMS`
set to a folder with MAME's `apple3.zip`; see
[SIMULATOR.md](SIMULATOR.md)), and try some disks in the live simulator
(`tools/hostsim/live.sh`). Then build the kernels (`./build_sdcard.sh`)
and try them on a Pi.

## circle-stdlib (Circle and newlib)

circle-stdlib is a submodule in `third_party/circle-stdlib`, pinned to the
same revision BMC64 uses. `make_all.sh` resets Circle and circle-newlib
(Circle's C library) and applies the patches in `src/patches/` to them
before building: `circle_*.diff` to Circle (multi-core and the USB FIQ,
`BUG_ON` off for VCHIQ on core 1, Logitech Bolt keyboards, the TCP receive
window for the web UI's uploads, FatFs's fast seek) and `newlib_*.diff` to
circle-newlib (fast seek in big files, 64-bit file positions). Each is
described in `src/patches/README.md`.

To update, move the submodule to a new circle-stdlib release, run
`git submodule update --init --recursive`, then `./build_sdcard.sh`. If a
patch no longer applies, update it from the matching BMC64 patch or by
hand. `src/fbl.cpp` and `src/vchiqsoundbasedevice.cpp` use Circle's VC4
addon and may need the same changes BMC64 makes when it updates Circle.
