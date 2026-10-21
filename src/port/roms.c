/*
 * roms.c - the TI's ROMs on the card, for BMTI994A.
 *
 * Texas Instruments' ROMs (the console's ROM and GROMs, the Disk
 * Controller's and the Speech Synthesizer's) are copyrighted and not on
 * the card: the user copies them to its roms folder (roms/README.txt). At
 * each start, what ti99sim needs is made from them (roms_make.cpp):
 *
 *   TI-994A.ctg    the console, from MAME's or Classic99's dumps
 *   ti-disk.ctg    the Disk Controller, from disk.bin (or MAME's halves)
 *   spchrom.bin    the speech ROM, from MAME's two halves
 *   name.ctg       from any name.dat recipe (ti99sim's convert-ctg format)
 *
 * unless they're there already. Every console ROM cartridge in roms can be
 * chosen in the menu (Machine, Console ROM): a TI-99/4A's, a QI console's
 * or a modified one.
 *
 * Cartridges in their ROM files (name-C.bin and the others of the
 * cartridge) are made into name.ctg in the cartridges folder when they are
 * first chosen.
 *
 * This file is part of BMTI994A, a bare metal TI-99/4A emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "../host.h"
#include "bmti994a.h"
#include "roms_make.h"

#define MAX_CONSOLES 16

static char console_paths[MAX_CONSOLES][512];
static char console_names[MAX_CONSOLES][64];
static int console_count;
static int speech_rom, disk_rom;

static int exists(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

/* NAME in the roms folder, whatever its case: its path in PATH. */
static int find_rom(const char *name, char *path, unsigned size)
{
	char dir[256];
	DIR *d;
	struct dirent *e;
	int found = FALSE;
	bmti994a_card_path(dir, sizeof dir, "roms", "");
	d = opendir(dir);
	if (d == NULL)
		return FALSE;
	while ((e = readdir(d)) != NULL) {
		if (strcasecmp(e->d_name, name) == 0) {
			bmti994a_card_path(path, size, "roms", e->d_name);
			found = TRUE;
			break;
		}
	}
	closedir(d);
	return found;
}

static int has_ext(const char *name, const char *ext)
{
	const char *dot = strrchr(name, '.');
	return dot != NULL && strcasecmp(dot, ext) == 0;
}

/* Every name.dat in DIR without its name.ctg: made. */
static void make_from_recipes(const char *dir_name)
{
	char dir[256];
	DIR *d;
	struct dirent *e;
	bmti994a_card_path(dir, sizeof dir, dir_name, "");
	d = opendir(dir);
	if (d == NULL)
		return;
	while ((e = readdir(d)) != NULL) {
		char dat[512], ctg[512], name[256];
		if (e->d_name[0] == '.' || !has_ext(e->d_name, ".dat"))
			continue;
		snprintf(name, sizeof name, "%s", e->d_name);
		bmti994a_card_path(dat, sizeof dat, dir_name, name);
		strcpy(strrchr(name, '.'), ".ctg");
		bmti994a_card_path(ctg, sizeof ctg, dir_name, name);
		if (!exists(ctg) && ti_make_from_dat(dat, ctg) != 0)
			printf("BMTI994A: cannot make %s from %s\n", ctg, dat);
	}
	closedir(d);
}

static void find_consoles(void)
{
	char dir[256];
	DIR *d;
	struct dirent *e;
	console_count = 0;
	bmti994a_card_path(dir, sizeof dir, "roms", "");
	d = opendir(dir);
	if (d == NULL)
		return;
	while ((e = readdir(d)) != NULL && console_count < MAX_CONSOLES) {
		char path[512], title[64];
		if (e->d_name[0] == '.' || !has_ext(e->d_name, ".ctg"))
			continue;
		bmti994a_card_path(path, sizeof path, "roms", e->d_name);
		if (ti_ctg_kind(path, title, sizeof title) != TI_CTG_CONSOLE)
			continue;
		snprintf(console_paths[console_count], sizeof console_paths[0], "%s", path);
		snprintf(console_names[console_count], sizeof console_names[0], "%.63s",
		         title[0] ? title : e->d_name);
		console_count++;
	}
	closedir(d);
}

void bmti994a_roms_prepare(void)
{
	char roms[256], path[512];
	bmti994a_card_path(roms, sizeof roms, "roms", "");
	mkdir(roms, 0777);
	if (!find_rom("TI-994A.ctg", path, sizeof path)) {
		bmti994a_card_path(path, sizeof path, "roms", "TI-994A.ctg");
		ti_make_console(roms, path);
	}
	if (!find_rom("ti-disk.ctg", path, sizeof path)) {
		bmti994a_card_path(path, sizeof path, "roms", "ti-disk.ctg");
		ti_make_disk_controller(roms, path);
	}
	if (!find_rom("spchrom.bin", path, sizeof path)) {
		bmti994a_card_path(path, sizeof path, "roms", "spchrom.bin");
		ti_make_speech_rom(roms, path);
	}
	make_from_recipes("roms");
	make_from_recipes("cartridges");
	find_consoles();
	speech_rom = find_rom("spchrom.bin", path, sizeof path);
	disk_rom = find_rom("ti-disk.ctg", path, sizeof path);
	printf("BMTI994A: %d console ROM(s)%s%s\n", console_count,
	       speech_rom ? ", the speech ROM" : "", disk_rom ? ", the Disk Controller's ROM" : "");
}

int bmti994a_console_count(void)
{
	return console_count;
}

const char *bmti994a_console_path(int n)
{
	return n >= 0 && n < console_count ? console_paths[n] : "";
}

const char *bmti994a_console_name(int n)
{
	return n >= 0 && n < console_count ? console_names[n] : "";
}

const char *bmti994a_default_console(void)
{
	const char *chosen = host_option("console", "");
	int i;
	for (i = 0; i < console_count; i++)
		if (strcmp(console_paths[i], chosen) == 0)
			return console_paths[i];
	for (i = 0; i < console_count; i++) {
		const char *slash = strrchr(console_paths[i], '/');
		if (strcasecmp(slash ? slash + 1 : console_paths[i], "TI-994A.ctg") == 0)
			return console_paths[i];
	}
	return console_count > 0 ? console_paths[0] : NULL;
}

int bmti994a_have_speech_rom(void)
{
	return speech_rom;
}

int bmti994a_have_disk_rom(void)
{
	return disk_rom;
}

int bmti994a_cartridge_file(const char *path, char *ctg, unsigned size)
{
	char name[128], dir[256];
	if (has_ext(path, ".ctg")) {
		if (!exists(path))
			return -1;
		snprintf(ctg, size, "%s", path);
		return 0;
	}
	if (!ti_is_cartridge_rom(path))
		return -1;
	ti_cartridge_rom_name(path, name, sizeof name);
	bmti994a_card_path(dir, sizeof dir, "cartridges", "");
	mkdir(dir, 0777);
	bmti994a_card_path(ctg, size, "cartridges", name);
	if (exists(ctg))
		return 0;
	return ti_make_cartridge(path, ctg);
}
