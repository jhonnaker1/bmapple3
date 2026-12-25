/*
 * media.h - the Apple III's drives and what is in them (media.c).
 *
 * This file is part of BMApple3, a bare metal Apple III emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMAPPLE3_MEDIA_H_
#define BMAPPLE3_MEDIA_H_

#include <stddef.h>

#include "bmapple3.h"

/* The drives, by number: the floppy drives .D1 to .D4. */
enum { MEDIA_DRIVES = BMAPPLE3_DRIVES };

/* The image types they take (lower case, NULL at the end). */
extern const char *const bmapple3_floppy_exts[];

struct bmapple3_drive {
	char id[8];          /* "d1" */
	char name[16];       /* "Drive .D1" */
	const char *kind;    /* "floppy" */
	const char *image;   /* the path, or NULL */
};

void bmapple3_media_get(int drive, struct bmapple3_drive *d);

/* Puts the image PATH in DRIVE, in place of the one there, or takes that out,
   as the Apple III runs. FALSE if it can't be done, with the reason in WHY. */
int bmapple3_media_insert(int drive, const char *path, char *why, size_t size);
int bmapple3_media_eject(int drive, char *why, size_t size);

#endif /* BMAPPLE3_MEDIA_H_ */
