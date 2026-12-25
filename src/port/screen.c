/*
 * screen.c - the Apple III's screen on the display, for BMApple3.
 *
 * The core (src/apple3) draws the Apple III's picture as 560x192 palette
 * indices once a frame: its 80-column text and its 560-dot graphics are
 * that wide, and the 40-column modes are drawn with each dot twice. A
 * monitor showed those 192 lines filling a 4:3 screen, so each is drawn
 * twice into the display's RGB565 frame buffer: 560x384.
 *
 * The colours: the core's palette (MAME's, which follows the Sara
 * emulator's) for an RGB monitor, or the picture's brightness in the green
 * of Apple's Monitor III, in amber or in white (palette=).
 *
 * This file is part of BMApple3, a bare metal Apple III emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>
#include <string.h>

#include "../host.h"
#include "a3core.h"
#include "bmapple3.h"
#include "profiles.h"

static const char *const palette_names[BMAPPLE3_PALETTES] = {
	"Colour (RGB Monitor)", "Green Screen", "Amber Screen", "White Screen"
};

/* The phosphors' colours at full brightness. */
static const uint8_t tints[BMAPPLE3_PALETTES][3] = {
	{255, 255, 255}, {51, 255, 102}, {255, 176, 0}, {240, 240, 228}
};

static uint16_t *fb;               /* the display's */
static int fb_pitch;
static int palette = -1;
static uint16_t colours[32];       /* the core's palette in RGB565 */
static int colours_for = -1;

int bmapple3_palette(void)
{
	if (palette < 0) {
		palette = bmapple3_option_int("palette", 0);
		if (palette < 0 || palette >= BMAPPLE3_PALETTES)
			palette = 0;
	}
	return palette;
}

void bmapple3_set_palette(int p)
{
	char text[4];
	if (p < 0 || p >= BMAPPLE3_PALETTES)
		return;
	palette = p;
	snprintf(text, sizeof text, "%d", p);
	bmapple3_save_setting("palette", text);
}

const char *bmapple3_palette_name(int p)
{
	return p >= 0 && p < BMAPPLE3_PALETTES ? palette_names[p] : "";
}

void bmapple3_screen_init(uint16_t *pixels, int pitch_px)
{
	fb = pixels;
	fb_pitch = pitch_px;
	bmapple3_palette();
}

/* An XRGB8888 pixel in RGB565, in the monitor's colour. */
static uint16_t to565(uint32_t p, int pal)
{
	unsigned r = (p >> 16) & 0xff, g = (p >> 8) & 0xff, b = p & 0xff;
	if (pal != 0) {
		unsigned y = (299 * r + 587 * g + 114 * b + 500) / 1000;
		r = tints[pal][0] * y / 255;
		g = tints[pal][1] * y / 255;
		b = tints[pal][2] * y / 255;
	}
	return (uint16_t) (((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3));
}

static void make_colours(void)
{
	const uint32_t *pal = a3_palette();
	int p = bmapple3_palette(), i;
	if (colours_for == p)
		return;
	for (i = 0; i < 32; i++)
		colours[i] = to565(pal[i], p);
	colours_for = p;
}

/* The Grafex-32's screen (F10): its own picture, white on black (in the
   monitor's colour), each line twice if there is room. */
static int grafex_shown;
static int view_w = A3_SCREEN_W, view_h = A3_SCREEN_H * 2;
static const uint8_t *g_dots;      /* the Grafex's picture, drawn by fetch_grafex */
static int g_w, g_h, g_have;

static void fetch_grafex(void)
{
	g_have = FALSE;
	if (!grafex_shown)
		return;
	if (a3_grafex_screen(&g_dots, &g_w, &g_h) < 0)
		grafex_shown = FALSE;   /* the card was taken out */
	else
		g_have = g_w > 0 && g_h > 0;
}

void bmapple3_toggle_grafex(void)
{
	const uint8_t *dots;
	int w, h;
	if (!grafex_shown && a3_grafex_screen(&dots, &w, &h) < 0)
		return;
	grafex_shown = !grafex_shown;
	fetch_grafex();
	bmapple3_video_settings_changed();
}

/* The size of the picture shown now (after fetch_grafex): the Apple III's
   or the Grafex's. */
static void current_view(int *w, int *h, int *twice)
{
	*w = A3_SCREEN_W;
	*h = A3_SCREEN_H * 2;
	*twice = TRUE;
	if (!g_have)
		return;
	*twice = g_h * 2 <= BMAPPLE3_FB_H;
	*w = g_w < BMAPPLE3_FB_W ? g_w : BMAPPLE3_FB_W;
	*h = *twice ? g_h * 2 : (g_h < BMAPPLE3_FB_H ? g_h : BMAPPLE3_FB_H);
}

static int grafex_copy(void)
{
	int w, h, twice, x, y;
	uint16_t black, white;
	if (!g_have)
		return FALSE;
	current_view(&w, &h, &twice);
	black = to565(0x000000, bmapple3_palette());
	white = to565(0xffffff, bmapple3_palette());
	for (y = 0; y < (twice ? h / 2 : h); y++) {
		const uint8_t *s = g_dots + (size_t) y * g_w;
		uint16_t *dst = fb + (size_t) y * (twice ? 2 : 1) * fb_pitch;
		for (x = 0; x < w; x++)
			dst[x] = s[x] ? white : black;
		if (twice)
			memcpy(dst + fb_pitch, dst, (size_t) w * sizeof *dst);
	}
	return TRUE;
}

/* The core draws a new picture each frame: all of it is copied, each line
   twice. */
int bmapple3_screen_copy(int force)
{
	const uint8_t *src = a3_screen();
	int x, y, w, h, twice;
	(void) force;
	if (fb == NULL)
		return FALSE;
	/* the picture's size changed (the Grafex shown, or its mode set) */
	fetch_grafex();
	current_view(&w, &h, &twice);
	if (w != view_w || h != view_h) {
		view_w = w;
		view_h = h;
		bmapple3_video_settings_changed();
		return TRUE;
	}
	if (grafex_copy())
		return TRUE;
	make_colours();
	for (y = 0; y < A3_SCREEN_H; y++) {
		const uint8_t *s = src + (size_t) y * A3_SCREEN_W;
		uint16_t *dst = fb + (size_t) y * 2 * fb_pitch;
		for (x = 0; x < A3_SCREEN_W; x++)
			dst[x] = colours[s[x] & 31];
		memcpy(dst + fb_pitch, dst, A3_SCREEN_W * sizeof *dst);
	}
	return TRUE;
}

void bmapple3_screen_dirty_bottom(void)
{
}

void bmapple3_screen_view(int *w, int *h, double *aspect)
{
	int twice;
	fetch_grafex();
	current_view(w, h, &twice);
	*aspect = 4.0 / 3.0;
}
