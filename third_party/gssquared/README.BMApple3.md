# GSSquared, the parts BMApple3 uses

From GSSquared, the Apple II / IIgs emulator by Jawaid Bazyar
(https://github.com/jawaidbazyar2/gssquared), commit
1d05a8bd2231df4108a297f3c824e652dc383368 (2026-11-17). GNU General Public
License version 3 or later, as each file's header says.

Only these files, at their places in GSSquared's `src/`:

- `cpus/base_6502.cpp`, `cpus/cpu_traits.hpp`, `opcodes.hpp`: the 6502 core.
  BMApple3 builds it with its own stand-ins for `cpu.hpp`, `NClock.hpp` and
  `gs2.hpp` (`src/apple3/shim/`).
- `util/woz.*`, `util/woz_nibblizer*.*`, `util/media.hpp`: WOZ images, and
  140K disk images made into WOZ bit streams and back.

BMApple3's changes, all in `cpus/base_6502.cpp` and marked "BMApple3":

- `mmu->sync_begin()` / `mmu->sync_end()` around each opcode fetch (the
  6502's SYNC pin, which ends the Apple III's extended indirect addressing);
- NMI (`cpu->nmi_pending`), which GSSquared's Apple II machines don't have;
- `invalid_opcode()` prints only the first 8 unknown opcodes (a program
  running off into data printed one line per instruction, which on the Pi
  goes to the SD card's log and stalled the emulator).

And in `util/woz_nibblizer_525.cpp` and `util/woz.cpp`, marked "BMApple3":
the whole-disk buffers (`disk_image_t`, 140K, and `nibblized_disk_t`) are
static instead of local, as a Circle core has a 128K stack; and in
`export_block_image()` the write's result is read the right way (it
returns true when it worked, which was taken for a failure, so every save
was retried), its buffer is freed, and an image with tracks that don't
decode is left as it was instead of being written with zeroed sectors.
Saving checks that everything was written (`write_disk_image_po_do()`, from
GSSquared 5cfc3f93, and `Woz::save()`'s `fclose()`); on a full card the
changes counted as saved. A 140K image is written in one write, not 35, and
`Woz::save()` writes a new file which then takes the old one's place, so a
power cut or a full card doesn't lose the disk.

The Disk III code in `src/apple3/a3disk.cpp` is adapted from GSSquared's
`devices/floppy/Floppy_woz.cpp`, `Floppy525_woz.cpp` and
`devices/diskii/diskii_controller.hpp`.
