/*
 * posix_extra.c - POSIX functions SDLTRS and BMTRS80 use that
 * circle-newlib lacks.
 *
 * access(): BMTRS80 checks the ROMs and disks are there. Everything on
 * the SD card can be read and written (from BMCoco and BMAtariST).
 *
 * chmod(), umask(): SDLTRS's "make a blank disk" (trs_mkdisk.c) sets a new
 * image's permissions. newlib declares them but Circle doesn't have them:
 * FatFs files have none to set, so they do nothing.
 *
 * Only the Pi needs these: the PC test harness (tools/hostsim) has its C
 * library's.
 *
 * From BMAtariST's src/port/posix_extra.c.
 *
 * This file is part of BMTRS80, a bare metal TRS-80 emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMTRS80_HOST_LIBC

#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>

int access(const char *path, int mode)
{
	struct stat st;
	(void) mode;
	return stat(path, &st);
}

int chmod(const char *path, mode_t mode)
{
	(void) path;
	(void) mode;
	return 0;
}

mode_t umask(mode_t mask)
{
	(void) mask;
	return 0;
}

#endif /* BMTRS80_HOST_LIBC */
