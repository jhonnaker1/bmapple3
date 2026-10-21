/*
 * vdp_render.h - draws the TMS9918A's picture (vdp_render.cpp).
 *
 * This file is part of BMTI994A, a bare metal TI-99/4A emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMTI994A_VDP_RENDER_H_
#define BMTI994A_VDP_RENDER_H_

#include <stdint.h>

#define VDP_W 256
#define VDP_H 192

#ifdef __cplusplus
extern "C" {
#endif

/* Draws the picture the TMS9918A's registers REGS (0-7) and 16K of video
   memory VRAM make into OUT (VDP_W x VDP_H), as colours 0-15, with the
   backdrop for what's transparent. SPRITE_LIMIT: at most four sprites on a
   line, as on the TI. */
void vdp_render(const uint8_t regs[8], const uint8_t *vram, uint8_t *out, int sprite_limit);

#ifdef __cplusplus
}
#endif

#endif /* BMTI994A_VDP_RENDER_H_ */
