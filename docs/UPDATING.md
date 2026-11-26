# Updating TI-99/Sim and Circle

## TI-99/Sim

TI-99/Sim is a git submodule in `third_party/ti99sim`. Its author, Marc
Rousseau, publishes it as source archives on
https://www.mrousseau.org/programs/ti99sim/ (0.16.0, May 2020, is the
latest); the submodule is https://github.com/apullin/ti99sim, which has
0.16.0 as released (checked against the archive) with a CMake build added.
It is used unmodified; everything specific to BMTI994A is in `src/port/`:

| File | What it has to do with TI-99/Sim |
|---|---|
| `src/port/ti99sim.mk` | The list of TI-99/Sim source files to compile (its `src/core/Makefile`), and its compiler options (its `rules.mak`) |
| `src/port/ti_support.cpp` | Replaces `src/core/support.cpp`: the same functions, for the SD card's folders, with a SHA-1 of its own |
| `src/port/ti_stateobject.cpp` | Builds `src/core/stateobject.cpp`, with its `store()`/`load()` made for the number types the 32-bit Pi and macOS have |
| `src/port/compat/` | `endian.h` (newlib and macOS have none) and a header included before each TI-99/Sim file |
| `src/port/machine.cpp` | Subclasses `cTI994A` (the frame loop: the CPU stops at the TMS9918A's retrace) and `cTMS9919` (the sound, as `src/sdl/tms9919-sdl.cpp` makes it); builds the TI as `src/sdl/main.cpp` does |
| `src/port/vdp_render.cpp` | Draws the TMS9918A's picture (`src/sdl/tms9918a-sdl.cpp` draws it for SDL) |
| `src/port/keymap.cpp` | The keyboard, with the TMS9901's virtual keys, as `src/sdl/ti994a-sdl.cpp` |
| `src/port/roms_make.cpp` | Makes `.ctg` files with `cCartridge`, reading `.dat` recipes as `src/util/convert.cpp` does |
| `src/port/screen.c` | TI-99/Sim's colour tables (`src/sdl/main.cpp`) |

To move to a newer TI-99/Sim:

1. Point the submodule at the new version: a commit of the GitHub copy, or,
   for a release only on the web site, a copy of its archive (check the
   archive against the copy first).
2. Compare `src/core/Makefile` with `TI99SIM_CORE_SRCS` in
   `src/port/ti99sim.mk`, and `src/core/support.cpp` and
   `include/support.hpp` with `src/port/ti_support.cpp`. Compare the SDL
   front end (`src/sdl/`) with `src/port/machine.cpp` and `keymap.cpp`:
   new virtual functions in `cTI994A`, `cTMS9919`, `iTMS9901`, how the
   devices are loaded.
3. Build and test on the PC first: `tools/hostsim/run_tests.sh` (with
   `BMTI994A_ROMS` set to a folder with the TI's ROMs), and try some
   cartridges in the live simulator (`tools/hostsim/live.sh`). Then build
   the kernels (`./build_sdcard.sh`) and try them on a Pi.
4. Update the version in `docs/THIRD_PARTY.md` and
   `sdcard/licenses/ti99sim.txt`, and commit:

   ```
   git add third_party/ti99sim src/port docs/THIRD_PARTY.md sdcard/licenses/ti99sim.txt
   git commit -m "Update TI-99/Sim to <version>"
   ```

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
