/*
 * roms_make.cpp - makes ti99sim's ROM files from ROM dumps, for BMTI994A.
 *
 * ti99sim runs cartridges in its own .ctg format: the console's ROM and
 * GROMs are one (TI-994A.ctg), each peripheral's ROM another (ti-disk.ctg
 * for the Disk Controller), and each cartridge one. Its convert-ctg program
 * makes them from the ROM dumps other emulators use, following a recipe
 * (a .dat file: ti99sim's roms/ti-994a.dat for the console). BMTI994A
 * makes them on the Pi instead, from the dumps the user copies to the card
 * (roms.c says when):
 *
 * - The console: MAME's (994a_rom_hb.u610 and 994a_rom_lb.u611, the ROM's
 *   high and low bytes, and 994a_grom0.u500 to 994a_grom2.u502), or the
 *   older MAME sets' and Classic99's 994arom.bin and 994agrom.bin, as
 *   ti99sim's ti-994a.dat has them, with its 32K Memory Expansion.
 * - The Disk Controller: disk.bin (ti-disk.dat), or MAME's fdc_dsr.u26
 *   and fdc_dsr.u27.
 * - The speech ROM: ti99sim reads spchrom.bin itself; MAME's two halves
 *   (cd2325a.u2a and cd2326a.u2b) are joined into one, each byte's bits
 *   turned round.
 * - Cartridges as ROM files (.bin): name-C.bin (or name-8.bin) is the ROM
 *   at >6000, in banks of 8K if it's bigger; name-9.bin the same with its
 *   banks the other way round (the "inverted" bank switching); name-D.bin
 *   its second bank (the old way of dumping two); name-G.bin its GROMs
 *   from >6000. The files of a cartridge are found from any of them.
 * - Any .dat recipe (convert-ctg's format), with the files it names in the
 *   same folder.
 *
 * The .dat reader follows convert-ctg's (ti99sim's src/util/convert.cpp,
 * ReadFile() and ReadBank(), by Marc Rousseau, GPL version 2 or later),
 * for the recipes that name files.
 *
 * This file is part of BMTI994A, a bare metal TI-99/4A emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>

#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "common.hpp"
#include "cartridge.hpp"

#include "roms_make.h"

/* ---- Files ------------------------------------------------------------------ */

/* NAME in DIR, whatever its case. */
static std::string find_file(const std::string &dir, const char *name)
{
	std::string found;
	DIR *d = opendir(dir.c_str());
	struct dirent *e;
	if (d == nullptr)
		return found;
	while ((e = readdir(d)) != nullptr) {
		if (strcasecmp(e->d_name, name) == 0) {
			found = dir + (dir.empty() || dir.back() == '/' ? "" : "/") + e->d_name;
			break;
		}
	}
	closedir(d);
	return found;
}

static bool read_file(const std::string &path, std::vector<UINT8> &data)
{
	FILE *f = fopen(path.c_str(), "rb");
	long size;
	if (f == nullptr)
		return false;
	fseek(f, 0, SEEK_END);
	size = ftell(f);
	fseek(f, 0, SEEK_SET);
	data.resize(size > 0 ? size : 0);
	bool ok = size > 0 && fread(data.data(), 1, size, f) == (size_t) size;
	fclose(f);
	return ok;
}

static bool read_named(const std::string &dir, const char *name, std::vector<UINT8> &data)
{
	std::string path = find_file(dir, name);
	return !path.empty() && read_file(path, data);
}

static std::string folder_of(const std::string &path)
{
	size_t slash = path.rfind('/');
	return slash == std::string::npos ? "." : path.substr(0, slash ? slash : 1);
}

/* ---- Banks ------------------------------------------------------------------ */

/* Bank BANK of MEMORY: SIZE bytes from DATA at OFFSET (zeros after the
   end), or RAM. A 6K GROM (the TI's are) gets its last 2K as a real one
   reads, as convert-ctg does it. */
static void set_bank(sMemoryRegion *memory, int bank, BANK_TYPE_E type, int size,
                     const std::vector<UINT8> *data, size_t offset, size_t length)
{
	UINT8 *ptr = new UINT8[size];
	memset(ptr, 0, size);
	if (data != nullptr && offset < data->size()) {
		if (length > data->size() - offset)
			length = data->size() - offset;
		if (length > (size_t) size)
			length = size;
		memcpy(ptr, data->data() + offset, length);
		if (size == GROM_BANK_SIZE && length == 0x1800)
			for (int i = 0; i < 0x0800; i++)
				ptr[0x1800 + i] = ptr[0x0800 + i] | ptr[0x1000 + i];
	}
	delete[] memory->Bank[bank].Data;
	memory->Bank[bank].Type = type;
	memory->Bank[bank].Flags = 0;
	memory->Bank[bank].Data = ptr;
	if (memory->NumBanks <= bank)
		memory->NumBanks = bank + 1;
}

static bool save(cCartridge *ctg, const char *out)
{
	if (!ctg->IsValid() || !ctg->SaveImage(out)) {
		printf("BMTI994A: cannot write %s\n", out);
		return false;
	}
	printf("BMTI994A: made %s (%s)\n", out, ctg->GetTitle() ? ctg->GetTitle() : "");
	return true;
}

/* ---- The console ------------------------------------------------------------ */

extern "C" int ti_make_console(const char *roms, const char *out)
{
	std::string dir = roms;
	std::vector<UINT8> rom, grom, hb, lb, g[3];
	static const char *const groms[3] = {"994a_grom0.u500", "994a_grom1.u501", "994a_grom2.u502"};

	if (read_named(dir, "994arom.bin", rom) && read_named(dir, "994agrom.bin", grom)) {
		/* ti-994a.dat's files. */
	} else if (read_named(dir, "994a_rom_hb.u610", hb) && read_named(dir, "994a_rom_lb.u611", lb)
	           && read_named(dir, groms[0], g[0]) && read_named(dir, groms[1], g[1])
	           && read_named(dir, groms[2], g[2])) {
		/* MAME's: the ROM in two chips, the high (even) bytes and the low,
		   and each GROM on its own. */
		rom.assign(0x2000, 0);
		for (size_t i = 0; i < 0x1000 && i < hb.size() && i < lb.size(); i++) {
			rom[i * 2] = hb[i];
			rom[i * 2 + 1] = lb[i];
		}
		grom.assign(0x6000, 0);
		for (int n = 0; n < 3; n++)
			memcpy(grom.data() + n * 0x2000, g[n].data(), g[n].size() < 0x1800 ? g[n].size() : 0x1800);
	} else {
		return -1;
	}

	cRefPtr<cCartridge> ctg = new cCartridge("");
	ctg->SetTitle("TI-99/4A Console");
	set_bank(ctg->GetCpuMemory(0), 0, BANK_ROM, ROM_BANK_SIZE, &rom, 0x0000, 0x1000);
	set_bank(ctg->GetCpuMemory(1), 0, BANK_ROM, ROM_BANK_SIZE, &rom, 0x1000, 0x1000);
	for (int n = 0; n < 3; n++)
		set_bank(ctg->GetGromMemory(n), 0, BANK_ROM, GROM_BANK_SIZE, &grom, n * 0x2000, 0x1800);
	/* The 32K Memory Expansion: >2000->3FFF and >A000->FFFF. */
	static const int ram[] = {2, 3, 10, 11, 12, 13, 14, 15};
	for (int bank : ram)
		set_bank(ctg->GetCpuMemory(bank), 0, BANK_RAM, ROM_BANK_SIZE, nullptr, 0, 0);
	return save(ctg, out) ? 0 : -1;
}

/* ---- The Disk Controller ------------------------------------------------------ */

extern "C" int ti_make_disk_controller(const char *roms, const char *out)
{
	std::string dir = roms;
	std::vector<UINT8> rom, a, b;
	if (!read_named(dir, "disk.bin", rom)) {
		if (!read_named(dir, "fdc_dsr.u26", a) || !read_named(dir, "fdc_dsr.u27", b))
			return -1;
		rom = a;
		rom.resize(0x1000);
		rom.insert(rom.end(), b.begin(), b.end());
	}
	cRefPtr<cCartridge> ctg = new cCartridge("");
	ctg->SetTitle("Disk Memory System");
	ctg->SetCRU(0x1100);
	set_bank(ctg->GetCpuMemory(4), 0, BANK_ROM, ROM_BANK_SIZE, &rom, 0x0000, 0x1000);
	set_bank(ctg->GetCpuMemory(5), 0, BANK_ROM, ROM_BANK_SIZE, &rom, 0x1000, 0x1000);
	return save(ctg, out) ? 0 : -1;
}

/* ---- The speech ROM ------------------------------------------------------------ */

extern "C" int ti_make_speech_rom(const char *roms, const char *out)
{
	std::string dir = roms;
	std::vector<UINT8> a, b;
	FILE *f;
	if (!read_named(dir, "cd2325a.u2a", a) || !read_named(dir, "cd2326a.u2b", b))
		return -1;
	a.resize(0x4000);
	b.resize(0x4000);
	/* MAME keeps each byte's bits the other way round (the TMS6100 sends
	   them out from bit 0); ti99sim reads them from bit 7. */
	for (auto *half : {&a, &b})
		for (auto &byte : *half) {
			UINT8 r = 0;
			for (int i = 0; i < 8; i++)
				if (byte & (1 << i))
					r |= 0x80 >> i;
			byte = r;
		}
	f = fopen(out, "wb");
	if (f == nullptr)
		return -1;
	bool ok = fwrite(a.data(), 1, a.size(), f) == a.size()
	          && fwrite(b.data(), 1, b.size(), f) == b.size();
	ok = fclose(f) == 0 && ok;
	printf("BMTI994A: %s %s\n", ok ? "made" : "cannot write", out);
	return ok ? 0 : -1;
}

/* ---- Cartridges as ROM files ------------------------------------------------- */

/* "Parsec" and its letter ('C') for "PARSECC.BIN" or "parsec-c.bin";
   0 if it isn't a cartridge's file. */
static int cartridge_letter(const std::string &path, std::string &stem, std::string &title)
{
	std::string name = path.substr(path.rfind('/') == std::string::npos ? 0 : path.rfind('/') + 1);
	size_t dot = name.rfind('.');
	if (dot == std::string::npos || dot < 2 || strcasecmp(name.c_str() + dot, ".bin") != 0)
		return 0;
	int letter = toupper((unsigned char) name[dot - 1]);
	if (strchr("CDG89", letter) == nullptr)
		return 0;
	stem = name.substr(0, dot - 1);
	title = stem;
	while (!title.empty() && (title.back() == '-' || title.back() == '_' || title.back() == ' '))
		title.pop_back();
	return letter;
}

extern "C" int ti_is_cartridge_rom(const char *path)
{
	std::string stem, title;
	return cartridge_letter(path, stem, title) != 0;
}

/* The cartridge's .ctg name for one of its ROM files: "Parsec.ctg". */
extern "C" void ti_cartridge_rom_name(const char *path, char *name, unsigned size)
{
	std::string stem, title;
	cartridge_letter(path, stem, title);
	snprintf(name, size, "%s.ctg", title.empty() ? "cartridge" : title.c_str());
}

/* ROM data in 8K banks, at >6000 (ROM banks 6 and 7, switched together). */
static void set_rom_banks(cCartridge *ctg, const std::vector<UINT8> &data, bool inverted, int first)
{
	int banks = (int) ((data.size() + 0x1fff) / 0x2000);
	if (banks > 256 - first)
		banks = 256 - first;
	for (int k = 0; k < banks; k++) {
		int slot = first + (inverted ? banks - 1 - k : k);
		set_bank(ctg->GetCpuMemory(6), slot, BANK_ROM, ROM_BANK_SIZE, &data, k * 0x2000, 0x1000);
		set_bank(ctg->GetCpuMemory(7), slot, BANK_ROM, ROM_BANK_SIZE, &data, k * 0x2000 + 0x1000, 0x1000);
	}
}

extern "C" int ti_make_cartridge(const char *path, const char *out)
{
	std::string stem, title, dir = folder_of(path);
	if (!cartridge_letter(path, stem, title))
		return -1;
	cRefPtr<cCartridge> ctg = new cCartridge("");
	ctg->SetTitle(title.c_str());
	std::vector<UINT8> data;
	int found = 0;
	static const char letters[] = "C89DG";
	for (const char *l = letters; *l; l++) {
		std::string name = stem + *l + ".bin";
		if (!read_named(dir, name.c_str(), data))
			continue;
		found++;
		switch (*l) {
		case 'C':
		case '8':
			set_rom_banks(ctg, data, false, 0);
			break;
		case '9':
			set_rom_banks(ctg, data, true, 0);
			break;
		case 'D':
			/* The second bank of a cartridge dumped as C and D. */
			set_rom_banks(ctg, data, false, ctg->GetCpuMemory(6)->NumBanks);
			break;
		case 'G':
			/* GROMs 3 to 7, from >6000. */
			for (int n = 0; n < 5 && (size_t) n * 0x2000 < data.size(); n++)
				set_bank(ctg->GetGromMemory(3 + n), 0, BANK_ROM, GROM_BANK_SIZE, &data, n * 0x2000,
				         0x2000);
			break;
		}
	}
	if (found == 0)
		return -1;
	return save(ctg, out) ? 0 : -1;
}

/* ---- .dat recipes ------------------------------------------------------------ */

/* The next line that isn't a comment ('*'), without leading space. */
static bool next_line(FILE *f, char *line, int size)
{
	do {
		char *p;
		if (fgets(line, size, f) == nullptr)
			return false;
		for (p = line; *p != '\0' && isspace((unsigned char) *p); p++)
			;
		memmove(line, p, strlen(p) + 1);
		line[strcspn(line, "\r\n")] = '\0';
	} while (line[0] == '*');
	return true;
}

extern "C" int ti_make_from_dat(const char *dat, const char *out)
{
	std::string dir = folder_of(dat);
	char line[256];
	FILE *f = fopen(dat, "r");
	if (f == nullptr)
		return -1;
	cRefPtr<cCartridge> ctg = new cCartridge("");
	sMemoryRegion *memory = nullptr;
	int size = 0, errors = 0;
	bool have = next_line(f, line, sizeof line);

	if (have && line[0] == '[') {
		line[strcspn(line, "]")] = '\0';
		ctg->SetTitle(line + 1);
		have = next_line(f, line, sizeof line);
	}
	while (have) {
		char word[16], type[16], file[200];
		int index;
		unsigned base, offset, length;
		if (line[0] != ';') {
			have = next_line(f, line, sizeof line);
			continue;
		}
		if (sscanf(line + 1, " CRU = %x", &base) == 1) {
			ctg->SetCRU(base);
		} else if (sscanf(line + 1, " %15s %d - %15s", word, &index, type) == 3
		           && strcmp(word, "BANK") == 0) {
			BANK_TYPE_E t = strcmp(type, "ROM") == 0 ? BANK_ROM
			                : strcmp(type, "RAMB") == 0 ? BANK_BATTERY_BACKED : BANK_RAM;
			if (memory == nullptr || index < 0 || index > 255) {
				errors++;
			} else if (t != BANK_ROM) {
				set_bank(memory, index, t, size, nullptr, 0, 0);
			} else if (!next_line(f, line, sizeof line)
			           || sscanf(line, "; FILE %199s %x %x", file, &offset, &length) != 3) {
				/* Only recipes that name files: not hex listings. */
				errors++;
				continue;
			} else {
				std::vector<UINT8> data;
				if (!read_named(dir, file, data)) {
					printf("BMTI994A: %s needs %s\n", dat, file);
					errors++;
				} else {
					set_bank(memory, index, t, size, &data, offset, length);
				}
			}
		} else if (sscanf(line + 1, " %15s %d", word, &index) == 2) {
			if (strcmp(word, "ROM") == 0 && index >= 0 && index < NUM_ROM_BANKS) {
				memory = ctg->GetCpuMemory(index);
				size = ROM_BANK_SIZE;
			} else if (strcmp(word, "GROM") == 0 && index >= 0 && index < NUM_GROM_BANKS) {
				memory = ctg->GetGromMemory(index);
				size = GROM_BANK_SIZE;
			} else {
				errors++;
			}
		}
		have = next_line(f, line, sizeof line);
	}
	fclose(f);
	if (errors > 0)
		return -1;
	return save(ctg, out) ? 0 : -1;
}

/* ---- What a .ctg is --------------------------------------------------------- */

extern "C" int ti_ctg_kind(const char *path, char *title, unsigned size)
{
	cRefPtr<cCartridge> ctg = new cCartridge(path);
	if (title != nullptr && size > 0)
		snprintf(title, size, "%s", ctg->GetTitle() ? ctg->GetTitle() : "");
	if (!ctg->IsValid())
		return TI_CTG_INVALID;
	if (ctg->GetCpuMemory(0)->NumBanks > 0)
		return TI_CTG_CONSOLE;
	if (ctg->GetCRU() != 0)
		return TI_CTG_DEVICE;
	return TI_CTG_CARTRIDGE;
}
