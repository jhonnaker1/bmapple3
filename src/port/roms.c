/*
 * roms.c - the Apple III's boot ROM, for BMApple3.
 *
 * The Apple III has one 4K ROM: the boot ROM that tests the machine and
 * starts SOS from the disk in the built-in drive. It is Apple's, so it
 * isn't on the card: the user puts it in the card's roms folder, under
 * MAME's name (apple3.rom, from MAME's apple3.zip; 4096 bytes). Rob
 * Justice's SOSHDBOOT ROM (soshdboot.bin, in the same zip) starts from a
 * hard disk instead; it is used when rom=soshdboot.bin says so.
 *
 * This file is part of BMApple3, a bare metal Apple III emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>
#include <string.h>

#include "../host.h"
#include "bmapple3.h"
#include "profiles.h"

const char *bmapple3_rom_name(void)
{
	const char *name = bmapple3_option("rom", "apple3.rom");
	return name[0] ? name : "apple3.rom";
}

int bmapple3_load_rom(uint8_t rom[4096])
{
	char path[300];
	FILE *f;
	size_t n;
	bmapple3_card_path(path, sizeof path, "roms", bmapple3_rom_name());
	f = fopen(path, "rb");
	if (f == NULL) {
		printf("BMApple3: no boot ROM: %s\n", path);
		return -1;
	}
	n = fread(rom, 1, 4096, f);
	fclose(f);
	if (n != 4096) {
		printf("BMApple3: %s isn't a 4K ROM\n", path);
		return -1;
	}
	printf("BMApple3: boot ROM %s\n", path);
	return 0;
}
