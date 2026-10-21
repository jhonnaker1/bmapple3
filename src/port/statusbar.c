/*
 * statusbar.c - the disk activity line, for BMTI994A.
 *
 * As in BMCoco, BMApple2 and BMAtariST: while the TI uses its disks (the
 * Disk Controller's ROM is switched in), a red light and "DSK" are shown at
 * the bottom left of the picture, and for a moment after, so a program
 * stuck loading can be seen to be. The disk_activity option (Video, Show
 * Disk Activity) turns it off.
 *
 * This file is part of BMTI994A, a bare metal TI-99/4A emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>

#include "../host.h"
#include "bmti994a.h"
#include "osd.h"
#include "ti_machine.h"

static double shown_until;
static double lit_until;

void bmti994a_draw_disk_activity(uint16_t *fb, int pitch_px, int w, int h)
{
	double now;
	if (!bmti994a_disk_activity())
		return;
	now = host_time();
	if (ti_disk_active()) {
		lit_until = now + 0.1;
		shown_until = now + 1.5;
	}
	if (now > shown_until)
		return;
	osd_draw_disk_status(fb, pitch_px, w, h, "DSK", now <= lit_until, FALSE);
	bmti994a_screen_dirty_bottom();
}
