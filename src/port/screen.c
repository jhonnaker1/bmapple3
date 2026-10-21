/*
 * screen.c - the TI's picture on the display, for BMTI994A.
 *
 * The TMS9918A's picture (vdp_render.cpp) is 256x192 pixels in 16
 * colours. On a TV it has a border round it in the backdrop colour: here
 * 14 pixels each side and 24 lines above and below, 284x240 in all, which
 * filled a 4:3 TV much as the TI's did. It is drawn doubled, 568x480, into
 * the display's RGB565 frame buffer (so the menu's notifications and the
 * disk light fit on it), once a frame, when it has changed.
 *
 * The colours: the TMS9918A makes its colours as a TV signal, not RGB, so
 * every emulator has its own idea of them. The choices are ti99sim's three
 * (its own, the one it has from measurements of the chip, and pure ones)
 * and black and white (from ti99sim's --bw).
 *
 * This file is part of BMTI994A, a bare metal TI-99/4A emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>
#include <string.h>

#include "../host.h"
#include "bmti994a.h"
#include "ti_machine.h"

#define BORDER_X 14
#define BORDER_Y 24
#define PICTURE_W (VDP_W + 2 * BORDER_X)
#define PICTURE_H (VDP_H + 2 * BORDER_Y)
#define SCALE 2

/* ti99sim's colour tables (src/sdl/main.cpp), colours 0-15: 0 is
   transparent, shown here as black. */
static const uint8_t palettes[3][16][3] = {
	{
		{0x00, 0x00, 0x00}, {0x00, 0x00, 0x00}, {0x48, 0x9c, 0x08}, {0x70, 0xbf, 0x88},
		{0x28, 0x3c, 0x8a}, {0x50, 0x6c, 0xcf}, {0xd0, 0x48, 0x00}, {0x00, 0xcc, 0xff},
		{0xd0, 0x58, 0x28}, {0xff, 0xa0, 0x40}, {0xfc, 0xf0, 0x50}, {0xff, 0xff, 0x80},
		{0x00, 0x80, 0x00}, {0xcd, 0x58, 0xcd}, {0xe0, 0xe0, 0xe0}, {0xff, 0xff, 0xff},
	}, {
		{0, 0, 0}, {0, 0, 0}, {33, 200, 66}, {94, 220, 120},
		{84, 85, 237}, {125, 118, 252}, {212, 82, 77}, {66, 235, 245},
		{252, 85, 84}, {255, 121, 120}, {212, 193, 84}, {230, 206, 128},
		{33, 176, 59}, {201, 91, 186}, {204, 204, 204}, {255, 255, 255},
	}, {
		{0x00, 0x00, 0x00}, {0x00, 0x00, 0x00}, {0x00, 0xcc, 0x00}, {0x00, 0xff, 0x00},
		{0x00, 0x00, 0x80}, {0x00, 0x00, 0xff}, {0x80, 0x00, 0x00}, {0x00, 0xff, 0xff},
		{0xcc, 0x00, 0x00}, {0xff, 0x00, 0x00}, {0xb0, 0xb0, 0x00}, {0xff, 0xff, 0x00},
		{0x00, 0x80, 0x00}, {0xb0, 0x00, 0xb0}, {0xcc, 0xcc, 0xcc}, {0xff, 0xff, 0xff},
	},
};

static const char *const palette_names[BMTI994A_PALETTES] = {
	"TI-99/Sim", "TMS9918A (measured)", "Pure Colours", "Black and White"
};

static uint16_t *fb;               /* the display's */
static int fb_pitch;
static uint16_t colours[16];
static int palette = -1;

static uint8_t shown[VDP_W * VDP_H];
static int shown_backdrop = -1;
static int bottom_dirty;

static void make_colours(void)
{
	int i, p = palette == 3 ? 1 : palette;
	for (i = 0; i < 16; i++) {
		int r = palettes[p][i][0], g = palettes[p][i][1], b = palettes[p][i][2];
		if (palette == 3) {
			int y = (299 * r + 587 * g + 114 * b + 500) / 1000;
			r = g = b = y;
		}
		colours[i] = (uint16_t) (((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3));
	}
}

int bmti994a_palette(void)
{
	if (palette < 0) {
		palette = host_option_int("palette", 1);
		if (palette < 0 || palette >= BMTI994A_PALETTES)
			palette = 1;
		make_colours();
	}
	return palette;
}

void bmti994a_set_palette(int p)
{
	char text[4];
	if (p < 0 || p >= BMTI994A_PALETTES)
		return;
	palette = p;
	make_colours();
	snprintf(text, sizeof text, "%d", p);
	bmti994a_save_setting("palette", text);
	shown_backdrop = -1;
}

const char *bmti994a_palette_name(int p)
{
	return p >= 0 && p < BMTI994A_PALETTES ? palette_names[p] : "";
}

void bmti994a_screen_init(uint16_t *pixels, int pitch_px)
{
	fb = pixels;
	fb_pitch = pitch_px;
	bmti994a_palette();
}

/* Picture lines Y0 to Y1 (in the picture with its border, 0 to
   PICTURE_H). */
static void copy_lines(int y0, int y1)
{
	const uint8_t *picture = ti_picture();
	uint16_t border = colours[ti_backdrop() & 15];
	int x, y;
	for (y = y0; y < y1; y++) {
		uint16_t *dst = fb + (size_t) y * SCALE * fb_pitch;
		if (y < BORDER_Y || y >= BORDER_Y + VDP_H) {
			for (x = 0; x < PICTURE_W * SCALE; x++)
				dst[x] = border;
		} else {
			const uint8_t *src = picture + (y - BORDER_Y) * VDP_W;
			for (x = 0; x < BORDER_X * SCALE; x++) {
				dst[x] = border;
				dst[(BORDER_X + VDP_W) * SCALE + x] = border;
			}
			for (x = 0; x < VDP_W; x++) {
				uint16_t c = colours[src[x] & 15];
				dst[(BORDER_X + x) * SCALE] = c;
				dst[(BORDER_X + x) * SCALE + 1] = c;
			}
		}
		memcpy(dst + fb_pitch, dst, PICTURE_W * SCALE * sizeof(*dst));
	}
}

/* How many of the picture's lines at the bottom are drawn over (osd.c's
   notification and statusbar.c's disk light). */
#define OVERLAY_LINES (48 / SCALE)

void bmti994a_screen_dirty_bottom(void)
{
	bottom_dirty = TRUE;
}

int bmti994a_screen_copy(int force)
{
	const uint8_t *picture = ti_picture();
	if (fb == NULL)
		return FALSE;
	if (force || ti_backdrop() != shown_backdrop || memcmp(picture, shown, sizeof shown) != 0) {
		memcpy(shown, picture, sizeof shown);
		shown_backdrop = ti_backdrop();
		copy_lines(0, PICTURE_H);
		bottom_dirty = FALSE;
		return TRUE;
	}
	if (bottom_dirty) {
		/* What was drawn over the picture last frame. */
		copy_lines(PICTURE_H - OVERLAY_LINES, PICTURE_H);
		bottom_dirty = FALSE;
	}
	return FALSE;
}

void bmti994a_screen_view(int *w, int *h, double *aspect)
{
	*w = PICTURE_W * SCALE;
	*h = PICTURE_H * SCALE;
	*aspect = 4.0 / 3.0;
}
