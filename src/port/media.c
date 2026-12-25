/*
 * media.c - putting disks in the Apple III's drives and taking them out, for the
 * web UI (webjob.c).
 *
 * The drives themselves are platform.c's: a disk changes as the
 * Apple III runs. What the menu leaves to whoever is choosing is checked here:
 * that the file is one for that drive, and that it isn't in another already
 * (two drives writing to one image ruin it). Hard disks are left to the
 * menu: changing one starts the Apple III afresh.
 *
 * The idea and the web UI's side are BMNeXT's, through BMAmiga.
 *
 * This file is part of BMApple3, a bare metal Apple III emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "media.h"

/* 140K disk images: DOS order (.dsk, .do), ProDOS order (.po), and
   bit-stream (.woz) or nibble (.nib) images. */
const char *const bmapple3_floppy_exts[] = {"dsk", "do", "po", "woz", "nib", NULL};

void bmapple3_media_get(int drive, struct bmapple3_drive *d)
{
	const char *image;
	memset(d, 0, sizeof *d);
	snprintf(d->id, sizeof d->id, "d%d", (drive & 3) + 1);
	snprintf(d->name, sizeof d->name, "Drive .D%d", (drive & 3) + 1);
	d->kind = "floppy";
	image = bmapple3_disk(drive);
	d->image = image[0] != '\0' ? image : NULL;
}

static int has_ext(const char *path, const char *const exts[])
{
	const char *slash = strrchr(path, '/');
	const char *dot = strrchr(slash != NULL ? slash : path, '.');
	int i;
	for (i = 0; dot != NULL && exts[i] != NULL; i++)
		if (strcasecmp(dot + 1, exts[i]) == 0)
			return TRUE;
	return FALSE;
}

/* Whether A and B are the same file: FAT's names don't differ in case, and
   settings can have a "./" or a "//" in a path. */
static int same_file(const char *a, const char *b)
{
	for (;;) {
		while (a[0] == '/' && (a[1] == '/' || (a[1] == '.' && a[2] == '/')))
			a += a[1] == '/' ? 1 : 2;
		while (b[0] == '/' && (b[1] == '/' || (b[1] == '.' && b[2] == '/')))
			b += b[1] == '/' ? 1 : 2;
		if (strncasecmp(a, b, 1) != 0)
			return FALSE;
		if (*a == '\0')
			return TRUE;
		a++;
		b++;
	}
}

/* Whether PATH can go in DRIVE; if not, WHY says so. */
static int usable(int drive, const char *path, char *why, size_t size)
{
	struct stat st;
	int other;
	if (stat(path, &st) != 0 || S_ISDIR(st.st_mode)) {
		snprintf(why, size, "The file can't be read.");
		return FALSE;
	}
	if (!has_ext(path, bmapple3_floppy_exts)) {
		snprintf(why, size, "Not a floppy disk image.");
		return FALSE;
	}
	if (st.st_size == 0) {
		snprintf(why, size, "The file is empty.");
		return FALSE;
	}
	for (other = 0; other < MEDIA_DRIVES; other++) {
		struct bmapple3_drive d;
		bmapple3_media_get(other, &d);
		if (other != drive && d.image != NULL && same_file(d.image, path)) {
			snprintf(why, size, "It is already in %s.", d.name);
			return FALSE;
		}
	}
	return TRUE;
}

int bmapple3_media_insert(int drive, const char *path, char *why, size_t size)
{
	char buf[640];
	if (drive < 0 || drive >= MEDIA_DRIVES) {
		snprintf(why, size, "There is no such drive.");
		return FALSE;
	}
	if (!bmapple3_have_rom()) {
		snprintf(why, size, "The Apple III has no boot ROM yet.");
		return FALSE;
	}
	path = bmapple3_menu_path(path, buf, sizeof buf);
	if (!usable(drive, path, why, size))
		return FALSE;
	if (bmapple3_set_disk(drive, path) != 0) {
		snprintf(why, size, "The image can't be used.");
		return FALSE;
	}
	return TRUE;
}

int bmapple3_media_eject(int drive, char *why, size_t size)
{
	struct bmapple3_drive d;
	if (drive < 0 || drive >= MEDIA_DRIVES) {
		snprintf(why, size, "There is no such drive.");
		return FALSE;
	}
	bmapple3_media_get(drive, &d);
	if (d.image == NULL) {
		snprintf(why, size, "There is nothing in it.");
		return FALSE;
	}
	bmapple3_set_disk(drive, NULL);
	return TRUE;
}
