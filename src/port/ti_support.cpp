/*
 * ti_support.cpp - ti99sim's support functions (src/core/support.cpp) for
 * BMTI994A.
 *
 * ti99sim looks for its files in ~/.ti99sim and in its install folder:
 * console/ (the console's ROMs and the cards': .ctg files, and the speech
 * ROM), cartridges/ and disks/. On the Pi everything is on the SD card,
 * in the folders the card comes with:
 *
 *   ti99sim's      the card's
 *   console/       roms/
 *   cartridges/    cartridges/
 *   disks/         disks/
 *
 * and anything else in the card's root (its saved cartridge memory, .ram).
 * Folders are listed with opendir() (the Arm toolchain's std::filesystem
 * can't list them on a bare metal system), and SHA-1s, which ti99sim
 * uses to recognise its ROM cartridges, are computed here (ti99sim uses
 * OpenSSL's on Linux).
 *
 * The functions are support.cpp's, from TI-99/Sim by Marc Rousseau (GPL
 * version 2 or later): LocateCartridge(), Is6K() and sha1() as they are
 * there.
 *
 * This file is part of BMTI994A, a bare metal TI-99/4A emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <map>

#include "common.hpp"
#include "cartridge.hpp"
#include "option.hpp"
#include "support.hpp"

extern "C" const char *bmti994a_sd_root(void);

/* The card's folder for one of ti99sim's. */
static std::filesystem::path card_folder(const std::filesystem::path &folder)
{
	std::filesystem::path root{bmti994a_sd_root()};
	if (folder.empty() || folder == ".")
		return root;
	if (folder == "console")
		return root / "roms";
	return root / folder;
}

/* For ti99sim's option parser (option.cpp), which the programs' main()s
   use: nothing in BMTI994A parses options with it. */
void PrintUsage()
{
}

std::filesystem::path GetCommonPath()
{
	return card_folder("");
}

std::filesystem::path GetHomePath()
{
	return card_folder("");
}

std::filesystem::path GetHomePath(const char *path)
{
	return path ? card_folder(path) : card_folder("");
}

std::filesystem::path CreateHomePath(const char *path)
{
	auto dir = GetHomePath(path);
	mkdir(dir.c_str(), 0777);
	return dir;
}

bool IsAbsolutePath(const std::filesystem::path &filename)
{
	return filename.is_absolute();
}

/* FatFs has no owners or permissions: a file can be written unless it's
   read only. */
bool IsWriteable(const std::filesystem::path &filename)
{
	struct stat st;
	return stat(filename.c_str(), &st) == 0 && (st.st_mode & S_IWUSR) != 0;
}

static bool has_extension(const char *name, const std::string &extension)
{
	const char *dot = strrchr(name, '.');
	if (extension.empty())
		return true;
	return dot != nullptr && strcasecmp(dot, extension.c_str()) == 0;
}

static bool is_dir(const std::filesystem::path &path)
{
	struct stat st;
	return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

static void list_folder(const std::filesystem::path &directory, const std::string &extension,
                        bool recurse, std::list<std::filesystem::path> &list)
{
	DIR *dir = opendir(directory.c_str());
	struct dirent *e;
	if (dir == nullptr)
		return;
	while ((e = readdir(dir)) != nullptr) {
		if (e->d_name[0] == '.')
			continue;
		auto path = directory / e->d_name;
		if (is_dir(path)) {
			if (recurse)
				list_folder(path, extension, true, list);
		} else if (has_extension(e->d_name, extension)) {
			list.push_back(path);
		}
	}
	closedir(dir);
}

std::list<std::filesystem::path> GetFiles(std::filesystem::path directory,
                                          const std::string &extension, bool recurse)
{
	std::list<std::filesystem::path> list;
	list_folder(directory, extension, recurse, list);
	list.sort();
	return list;
}

static bool readable(const std::filesystem::path &path)
{
	FILE *f = fopen(path.c_str(), "rb");
	if (f == nullptr)
		return false;
	fclose(f);
	return true;
}

/* A file in one of ti99sim's folders: the card's folder for it, then the
   card's root. */
std::filesystem::path LocateFile(const std::filesystem::path &directory,
                                 const std::filesystem::path &filename)
{
	if (filename.empty())
		return filename;
	if (filename.is_absolute())
		return readable(filename) ? filename : "";
	if (readable(card_folder(directory) / filename))
		return card_folder(directory) / filename;
	if (readable(card_folder("") / filename))
		return card_folder("") / filename;
	/* A path relative to where the emulator runs (the PC simulator). */
	if (readable(filename))
		return filename;
	return "";
}

std::list<std::filesystem::path> LocateFiles(const std::filesystem::path &directory,
                                             const std::string &extension)
{
	return GetFiles(card_folder(directory), extension, false);
}

std::filesystem::path LocateCartridge(const std::string &folder, const std::string &sha1)
{
	auto roms = LocateFiles(folder, ".ctg");

	for (auto &name : roms) {
		cRefPtr<cCartridge> ctg = new cCartridge(name);
		if (ctg->sha1() == sha1)
			return name;
	}

	return "";
}

std::filesystem::path LocateCartridge(const std::string &folder, const std::string &name,
                                      const std::list<std::string> &signatures)
{
	// Try to locate the cartridge by filename (legacy support)
	std::string romFile = LocateFile(folder, name);

	if (romFile.empty()) {
		// Try to find the cartridge using the supplied signatures
		for (auto &sha1 : signatures) {
			romFile = LocateCartridge(folder, sha1);
			if (!romFile.empty())
				return romFile;
		}
	}

	return romFile;
}

bool Is6K(const UINT8 *data, int size)
{
	if (size != 0x2000)
		return false;

	for (int i = 0; i < 0x0800; i++) {
		if (data[0x1800 + i] != (data[0x0800 + i] | data[0x1000 + i]))
			return false;
	}

	return true;
}

std::string sha1(const void *data, size_t length)
{
	SHA1Context sha1;

	sha1.Update(data, length);

	return sha1.Digest();
}

/* ---- SHA-1 (FIPS 180-4) ------------------------------------------------- */

namespace {

struct sha1_state {
	uint32_t h[5];
	uint64_t length;      /* bytes so far */
	uint8_t block[64];
	size_t used;
};

uint32_t rol(uint32_t x, int n)
{
	return (x << n) | (x >> (32 - n));
}

void sha1_block(sha1_state *s, const uint8_t *p)
{
	uint32_t w[80], a, b, c, d, e;
	int i;
	for (i = 0; i < 16; i++)
		w[i] = (uint32_t) p[i * 4] << 24 | (uint32_t) p[i * 4 + 1] << 16
		       | (uint32_t) p[i * 4 + 2] << 8 | p[i * 4 + 3];
	for (; i < 80; i++)
		w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
	a = s->h[0];
	b = s->h[1];
	c = s->h[2];
	d = s->h[3];
	e = s->h[4];
	for (i = 0; i < 80; i++) {
		uint32_t f, k, t;
		if (i < 20) {
			f = (b & c) | (~b & d);
			k = 0x5a827999;
		} else if (i < 40) {
			f = b ^ c ^ d;
			k = 0x6ed9eba1;
		} else if (i < 60) {
			f = (b & c) | (b & d) | (c & d);
			k = 0x8f1bbcdc;
		} else {
			f = b ^ c ^ d;
			k = 0xca62c1d6;
		}
		t = rol(a, 5) + f + e + k + w[i];
		e = d;
		d = c;
		c = rol(b, 30);
		b = a;
		a = t;
	}
	s->h[0] += a;
	s->h[1] += b;
	s->h[2] += c;
	s->h[3] += d;
	s->h[4] += e;
}

}  // namespace

void *CreateSHA1Context()
{
	sha1_state *s = new sha1_state;
	s->h[0] = 0x67452301;
	s->h[1] = 0xefcdab89;
	s->h[2] = 0x98badcfe;
	s->h[3] = 0x10325476;
	s->h[4] = 0xc3d2e1f0;
	s->length = 0;
	s->used = 0;
	return s;
}

bool UpdateSHA1Context(void *context, const void *data, size_t length)
{
	sha1_state *s = static_cast<sha1_state *>(context);
	const uint8_t *p = static_cast<const uint8_t *>(data);
	if (s == nullptr)
		return false;
	s->length += length;
	while (length > 0) {
		size_t n = 64 - s->used;
		if (n > length)
			n = length;
		memcpy(s->block + s->used, p, n);
		s->used += n;
		p += n;
		length -= n;
		if (s->used == 64) {
			sha1_block(s, s->block);
			s->used = 0;
		}
	}
	return true;
}

std::string GetDigest(void *context)
{
	static const char hex[] = "0123456789abcdef";
	sha1_state s = *static_cast<sha1_state *>(context);
	uint64_t bits = s.length * 8;
	uint8_t pad = 0x80, zero = 0, len[8];
	std::string sum;
	int i;
	UpdateSHA1Context(&s, &pad, 1);
	while (s.used != 56)
		UpdateSHA1Context(&s, &zero, 1);
	for (i = 0; i < 8; i++)
		len[i] = (uint8_t) (bits >> (56 - i * 8));
	UpdateSHA1Context(&s, len, 8);
	for (i = 0; i < 20; i++) {
		uint8_t byte = (uint8_t) (s.h[i / 4] >> (24 - (i % 4) * 8));
		sum += hex[byte >> 4];
		sum += hex[byte & 15];
	}
	return sum;
}

void ReleaseSHA1Context(void *context)
{
	delete static_cast<sha1_state *>(context);
}
