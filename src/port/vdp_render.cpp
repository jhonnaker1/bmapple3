/*
 * vdp_render.cpp - draws the TMS9918A's picture for BMTI994A.
 *
 * ti99sim's core TMS9918A (src/core/tms9918a.cpp) keeps the video chip's
 * registers, memory and status, and its SDL front end draws the picture
 * from them as the TI writes (tms9918a-sdl.cpp). BMTI994A draws the whole
 * picture once a frame instead, at the vertical retrace (machine.cpp), from
 * the chip's 16K of video memory and its registers: 256x192 pixels, each
 * one of the 16 TMS9918A colours (0 is transparent: the backdrop shows),
 * in all four of its modes (graphics I, graphics II "bitmap", multicolour
 * and 40 column text), with sprites: 8x8 or 16x16, magnified or not, at
 * most four on a line (the "fifth sprite" isn't drawn, as on the TI, unless
 * the limit is switched off), the lower numbered ones in front. Which
 * registers and memory each mode uses are as in Texas Instruments' TMS9918A
 * data manual.
 *
 * This file is part of BMTI994A, a bare metal TI-99/4A emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <cstdint>
#include <cstring>

#include "vdp_render.h"

namespace {

inline uint8_t colour_or(uint8_t c, uint8_t backdrop)
{
	return c ? c : backdrop;
}

/* Graphics I: 32x24 characters of 8x8, each group of eight characters
   with its two colours. */
void graphics1(const uint8_t *r, const uint8_t *vram, uint8_t *out, uint8_t bd)
{
	unsigned name = (r[2] & 0x0f) * 0x400;
	unsigned colour = r[3] * 0x40;
	unsigned pattern = (r[4] & 0x07) * 0x800;
	for (int y = 0; y < VDP_H; y++) {
		uint8_t *line = out + y * VDP_W;
		for (int col = 0; col < 32; col++) {
			uint8_t c = vram[(name + (y / 8) * 32 + col) & 0x3fff];
			uint8_t bits = vram[(pattern + c * 8 + (y & 7)) & 0x3fff];
			uint8_t cc = vram[(colour + c / 8) & 0x3fff];
			uint8_t fg = colour_or(cc >> 4, bd), bg = colour_or(cc & 15, bd);
			for (int b = 0; b < 8; b++)
				line[col * 8 + b] = (bits & (0x80 >> b)) ? fg : bg;
		}
	}
}

/* Graphics II: each third of the screen has 256 patterns of its own, each
   line of each with its own two colours. Registers 3 and 4 mask the
   tables (the TI's bitmap mode sets every bit). */
void graphics2(const uint8_t *r, const uint8_t *vram, uint8_t *out, uint8_t bd)
{
	unsigned name = (r[2] & 0x0f) * 0x400;
	unsigned colour = (r[3] & 0x80) << 6;
	unsigned colour_mask = ((r[3] & 0x7f) << 3) | 7;
	unsigned pattern = (r[4] & 0x04) << 11;
	unsigned pattern_mask = ((r[4] & 0x03) << 8) | (colour_mask & 0xff);
	for (int y = 0; y < VDP_H; y++) {
		uint8_t *line = out + y * VDP_W;
		unsigned third = (y / 64) * 256;
		for (int col = 0; col < 32; col++) {
			unsigned c = vram[(name + (y / 8) * 32 + col) & 0x3fff] + third;
			uint8_t bits = vram[(pattern + (c & pattern_mask) * 8 + (y & 7)) & 0x3fff];
			uint8_t cc = vram[(colour + (c & colour_mask) * 8 + (y & 7)) & 0x3fff];
			uint8_t fg = colour_or(cc >> 4, bd), bg = colour_or(cc & 15, bd);
			for (int b = 0; b < 8; b++)
				line[col * 8 + b] = (bits & (0x80 >> b)) ? fg : bg;
		}
	}
}

/* Multicolour: 64x48 blocks of 4x4 pixels, two blocks across a pattern
   byte. */
void multicolour(const uint8_t *r, const uint8_t *vram, uint8_t *out, uint8_t bd)
{
	unsigned name = (r[2] & 0x0f) * 0x400;
	unsigned pattern = (r[4] & 0x07) * 0x800;
	for (int y = 0; y < VDP_H; y++) {
		uint8_t *line = out + y * VDP_W;
		for (int col = 0; col < 32; col++) {
			uint8_t c = vram[(name + (y / 8) * 32 + col) & 0x3fff];
			uint8_t cc = vram[(pattern + c * 8 + ((y / 8) & 3) * 2 + ((y & 7) >> 2)) & 0x3fff];
			uint8_t left = colour_or(cc >> 4, bd), right = colour_or(cc & 15, bd);
			memset(line + col * 8, left, 4);
			memset(line + col * 8 + 4, right, 4);
		}
	}
}

/* Text: 40x24 characters of 6x8 (the patterns' left six columns), in
   register 7's two colours, with 8 pixels of the backdrop each side. */
void text(const uint8_t *r, const uint8_t *vram, uint8_t *out)
{
	unsigned name = (r[2] & 0x0f) * 0x400;
	unsigned pattern = (r[4] & 0x07) * 0x800;
	uint8_t bd = r[7] & 15;
	uint8_t fg = colour_or(r[7] >> 4, bd);
	for (int y = 0; y < VDP_H; y++) {
		uint8_t *line = out + y * VDP_W;
		memset(line, bd, 8);
		memset(line + 248, bd, 8);
		for (int col = 0; col < 40; col++) {
			uint8_t c = vram[(name + (y / 8) * 40 + col) & 0x3fff];
			uint8_t bits = vram[(pattern + c * 8 + (y & 7)) & 0x3fff];
			for (int b = 0; b < 6; b++)
				line[8 + col * 6 + b] = (bits & (0x80 >> b)) ? fg : bd;
		}
	}
}

void sprites(const uint8_t *r, const uint8_t *vram, uint8_t *out, int limit)
{
	unsigned attr = (r[5] & 0x7f) * 0x80;
	unsigned pattern = (r[6] & 0x07) * 0x800;
	int size = (r[1] & 0x02) ? 16 : 8;
	int mag = (r[1] & 0x01) ? 2 : 1;
	int extent = size * mag;
	int count = 0;
	struct {
		int x, y, colour;
		unsigned pat;
	} list[32];

	for (int i = 0; i < 32; i++) {
		const uint8_t *a = vram + ((attr + i * 4) & 0x3fff);
		int y = a[0];
		if (y == 0xd0)
			break;
		/* A sprite's line 0 is drawn on the line after its Y; the top
		   ones wrap round from 255. */
		if (y > 0xd0)
			y -= 256;
		list[count].y = y + 1;
		list[count].x = a[1] - ((a[3] & 0x80) ? 32 : 0);
		list[count].colour = a[3] & 15;
		list[count].pat = pattern + (size == 16 ? (a[2] & 0xfc) : a[2]) * 8;
		count++;
	}

	for (int y = 0; y < VDP_H; y++) {
		uint8_t covered[VDP_W + 64];
		int on_line = 0;
		memset(covered, 0, sizeof covered);
		for (int i = 0; i < count; i++) {
			int row = y - list[i].y;
			if (row < 0 || row >= extent)
				continue;
			if (limit && ++on_line > 4)
				break;
			if (list[i].colour == 0)
				continue;
			row /= mag;
			for (int px = 0; px < extent; px++) {
				int x = list[i].x + px;
				int col = px / mag;
				unsigned byte = list[i].pat + row + (col >= 8 ? 16 : 0);
				if (x < 0 || x >= VDP_W || covered[x])
					continue;
				if (vram[byte & 0x3fff] & (0x80 >> (col & 7))) {
					out[y * VDP_W + x] = (uint8_t) list[i].colour;
					covered[x] = 1;
				}
			}
		}
	}
}

}  // namespace

void vdp_render(const uint8_t regs[8], const uint8_t *vram, uint8_t *out, int sprite_limit)
{
	uint8_t bd = regs[7] & 15;
	int mode = ((regs[0] & 0x02) ? 1 : 0) | ((regs[1] & 0x08) ? 2 : 0) | ((regs[1] & 0x10) ? 4 : 0);

	if (!(regs[1] & 0x40)) {
		/* Blanked: only the backdrop. */
		memset(out, bd, VDP_W * VDP_H);
		return;
	}
	if (mode & 4) {
		/* Text (and the text modes the TMS9918A's M3 or M2 don't change
		   much): no sprites. */
		text(regs, vram, out);
		return;
	}
	if (mode & 2)
		multicolour(regs, vram, out, bd);
	else if (mode & 1)
		graphics2(regs, vram, out, bd);
	else
		graphics1(regs, vram, out, bd);
	sprites(regs, vram, out, sprite_limit);
}
