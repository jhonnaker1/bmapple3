/*
 * roms.c - the TRS-80's ROMs on the card, for BMTRS80.
 *
 * SDLTRS starts each model from one ROM file: level2.rom (the Model I's
 * Level II BASIC, 12K), model3.rom (the Model III's, 14K, which the Model
 * 4 starts from too) and model4p.rom (the Model 4P's boot ROM). They are in
 * the card's roms folder. Without one SDLTRS starts its own stand-in: a
 * message for the Model I, III and 4, and Peter Cervasio's free boot ROM
 * (from xtrs) for the 4P, which starts LS-DOS from a disk.
 *
 * Dumps of the ROM chips, as MAME names them, are put together into those
 * files the first time (if the files aren't there):
 *
 *   level2.rom   rom-a.z1, rom-b.z2, rom-c.z3 (MAME's trs80l2)
 *   model3.rom   8041364.u104, 8040332.u105 and 8040316c.u106 (or
 *                8040316b.u106) (trs80m3), or trs80m4.rom (trs80m4)
 *   model4p.rom  8075332.u69 (trs80m4p)
 *
 * The chips can be in the roms folder itself or in a folder of the MAME
 * set's name in it (roms/trs80l2/rom-a.z1).
 *
 * This file is part of BMTRS80, a bare metal TRS-80 emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../host.h"
#include "bmtrs80.h"

static const char *rom_name(int model)
{
	switch (model) {
	case 1: return "level2.rom";
	case 3:
	case 4: return "model3.rom";
	case 5: return "model4p.rom";
	}
	return "";
}

const char *bmtrs80_rom_path(int model)
{
	static char paths[3][300];
	int i = model == 1 ? 0 : model == 5 ? 2 : 1;
	bmtrs80_card_path(paths[i], sizeof paths[i], "roms", rom_name(model));
	return paths[i];
}

int bmtrs80_have_rom(int model)
{
	return access(bmtrs80_rom_path(model), R_OK) == 0;
}

/* Reads chip NAME (SIZE bytes) from the roms folder or roms/SET into BUF.
   Returns 0, or -1. */
static int read_chip(const char *set, const char *name, unsigned size, unsigned char *buf)
{
	char path[300], sub[96];
	FILE *f;
	size_t n;
	bmtrs80_card_path(path, sizeof path, "roms", name);
	f = fopen(path, "rb");
	if (f == NULL) {
		snprintf(sub, sizeof sub, "%s/%s", set, name);
		bmtrs80_card_path(path, sizeof path, "roms", sub);
		f = fopen(path, "rb");
	}
	if (f == NULL)
		return -1;
	n = fread(buf, 1, size + 1, f);
	fclose(f);
	if (n != size) {
		printf("BMTRS80: %s isn't %u bytes\n", path, size);
		return -1;
	}
	return 0;
}

struct chip {
	const char *name;
	unsigned size;
};

/* Puts CHIPS (from MAME's SET) together into the ROM file for MODEL. */
static int make_rom(int model, const char *set, const struct chip *chips, int count)
{
	unsigned char buf[0x4000];
	unsigned at = 0;
	const char *path = bmtrs80_rom_path(model);
	FILE *f;
	int i;
	for (i = 0; i < count; i++) {
		if (at + chips[i].size > sizeof buf || read_chip(set, chips[i].name, chips[i].size,
		                                                 buf + at) != 0)
			return -1;
		at += chips[i].size;
	}
	f = fopen(path, "wb");
	if (f == NULL || fwrite(buf, 1, at, f) != at) {
		if (f != NULL)
			fclose(f);
		unlink(path);
		printf("BMTRS80: cannot write %s\n", path);
		return -1;
	}
	fclose(f);
	printf("BMTRS80: made %s from %s's ROMs\n", path, set);
	return 0;
}

void bmtrs80_roms_prepare(void)
{
	static const struct chip level2[] = {
		{"rom-a.z1", 0x1000}, {"rom-b.z2", 0x1000}, {"rom-c.z3", 0x1000}
	};
	static const struct chip m3c[] = {
		{"8041364.u104", 0x2000}, {"8040332.u105", 0x1000}, {"8040316c.u106", 0x800}
	};
	static const struct chip m3b[] = {
		{"8041364.u104", 0x2000}, {"8040332.u105", 0x1000}, {"8040316b.u106", 0x800}
	};
	static const struct chip m4[] = { {"trs80m4.rom", 0x3800} };
	static const struct chip m4p[] = { {"8075332.u69", 0x1000} };
	char dir[300];
	bmtrs80_card_path(dir, sizeof dir, "roms", "");
	mkdir(dir, 0777);
	if (!bmtrs80_have_rom(1))
		make_rom(1, "trs80l2", level2, 3);
	if (!bmtrs80_have_rom(3) && make_rom(3, "trs80m3", m3c, 3) != 0
	    && make_rom(3, "trs80m3", m3b, 3) != 0)
		make_rom(3, "trs80m4", m4, 1);
	if (!bmtrs80_have_rom(5))
		make_rom(5, "trs80m4p", m4p, 1);
}
