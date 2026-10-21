/*
 * roms_make.h - makes ti99sim's ROM files from ROM dumps (roms_make.cpp).
 *
 * This file is part of BMTI994A, a bare metal TI-99/4A emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMTI994A_ROMS_MAKE_H_
#define BMTI994A_ROMS_MAKE_H_

#ifdef __cplusplus
extern "C" {
#endif

/* Each makes OUT from the dumps in the folder ROMS (or the file PATH, and
   the others of its cartridge), and returns 0, or -1 if they aren't all
   there or OUT can't be written. */
int ti_make_console(const char *roms, const char *out);
int ti_make_disk_controller(const char *roms, const char *out);
int ti_make_speech_rom(const char *roms, const char *out);
int ti_make_cartridge(const char *path, const char *out);
int ti_make_from_dat(const char *dat, const char *out);

/* Is PATH one of a cartridge's ROM files (name-C.bin, -D, -G, -8, -9)?
   Its .ctg's name ("name.ctg"). */
int ti_is_cartridge_rom(const char *path);
void ti_cartridge_rom_name(const char *path, char *name, unsigned size);

/* What a .ctg holds, and its title. */
#define TI_CTG_INVALID   0
#define TI_CTG_CONSOLE   1   /* the console's ROM (at >0000) */
#define TI_CTG_DEVICE    2   /* a peripheral's ROM (with a CRU address) */
#define TI_CTG_CARTRIDGE 3
int ti_ctg_kind(const char *path, char *title, unsigned size);

#ifdef __cplusplus
}
#endif

#endif /* BMTI994A_ROMS_MAKE_H_ */
