/*
 * sdl_shim.c - what SDL 1.2 does for SDLTRS, on the Pi (see compat/SDL.h).
 *
 * Surfaces are plain memory: 1, 8 or 32 bits a pixel (SDLTRS's character
 * and graphics bitmaps are 1 bit with a palette, its screen 32). The screen
 * surface is what SDL_SetVideoMode() makes; screen.c copies it to the
 * display when SDLTRS has updated it.
 *
 * Events: the keyboard's USB HID usages become SDL 1.2 key events (with
 * the character an American keyboard gives in .unicode, as SDL_EnableUNICODE
 * does), the mouse's moves and buttons mouse events. The emulator's hooks
 * (bmtrs80_poll(), in platform.c) run whenever SDLTRS looks for events or
 * waits: that is where the display, the sound and the menu are looked
 * after, as SDLTRS does all its work inside z80_run().
 *
 * Sound: SDLTRS's callback is asked for its samples by bmtrs80_sound_pull()
 * (audio.c) at its own rate, which audio.c converts to the Pi's.
 *
 * This file is part of BMTRS80, a bare metal TRS-80 emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "SDL.h"
#include "../host.h"
#include "bmtrs80.h"

/* ---- Errors -------------------------------------------------------------- */

static char error_text[128] = "";

char *SDL_GetError(void)
{
	return error_text;
}

int SDL_SetError(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(error_text, sizeof error_text, fmt, ap);
	va_end(ap);
	return -1;
}

int SDL_Init(Uint32 flags)
{
	return 0;
}

int SDL_InitSubSystem(Uint32 flags)
{
	return 0;
}

void SDL_Quit(void)
{
}

/* ---- Surfaces ---------------------------------------------------------- */

static int mask_shift(Uint32 mask)
{
	int s = 0;
	if (mask == 0)
		return 0;
	while (!(mask & 1)) {
		mask >>= 1;
		s++;
	}
	return s;
}

static int mask_loss(Uint32 mask)
{
	int bits = 0;
	while (mask) {
		bits += mask & 1;
		mask >>= 1;
	}
	return 8 - bits;
}

static void set_format(SDL_Surface *s, int depth, Uint32 r, Uint32 g, Uint32 b, Uint32 a)
{
	SDL_PixelFormat *f = &s->format_store;
	memset(f, 0, sizeof *f);
	s->format = f;
	f->BitsPerPixel = depth;
	f->BytesPerPixel = (depth + 7) / 8;
	f->alpha = 255;
	if (depth <= 8) {
		int i;
		s->palette_store.ncolors = 1 << depth;
		s->palette_store.colors = s->colors_store;
		/* SDL 1.2's default: black to white for 1 bit, else grey. */
		for (i = 0; i < s->palette_store.ncolors; i++) {
			Uint8 v = (Uint8) (i * 255 / (s->palette_store.ncolors - 1));
			s->colors_store[i].r = s->colors_store[i].g = s->colors_store[i].b = v;
			s->colors_store[i].unused = 0;
		}
		f->palette = &s->palette_store;
		return;
	}
	if (r == 0 && g == 0 && b == 0) {
		r = 0x00ff0000;
		g = 0x0000ff00;
		b = 0x000000ff;
	}
	f->Rmask = r;
	f->Gmask = g;
	f->Bmask = b;
	f->Amask = a;
	f->Rshift = mask_shift(r);
	f->Gshift = mask_shift(g);
	f->Bshift = mask_shift(b);
	f->Ashift = mask_shift(a);
	f->Rloss = mask_loss(r);
	f->Gloss = mask_loss(g);
	f->Bloss = mask_loss(b);
	f->Aloss = a ? mask_loss(a) : 8;
}

static SDL_Surface *new_surface(int w, int h, int depth, Uint32 r, Uint32 g, Uint32 b,
                                Uint32 a)
{
	SDL_Surface *s;
	if (depth != 1 && depth != 8 && depth != 32) {
		SDL_SetError("BMTRS80: no %d bit surfaces", depth);
		return NULL;
	}
	s = calloc(1, sizeof *s);
	if (s == NULL) {
		SDL_SetError("Out of memory");
		return NULL;
	}
	s->w = w;
	s->h = h;
	s->refcount = 1;
	set_format(s, depth, r, g, b, a);
	s->clip_rect.w = (Uint16) w;
	s->clip_rect.h = (Uint16) h;
	return s;
}

SDL_Surface *SDL_CreateRGBSurface(Uint32 flags, int width, int height, int depth,
                                  Uint32 Rmask, Uint32 Gmask, Uint32 Bmask, Uint32 Amask)
{
	SDL_Surface *s = new_surface(width, height, depth, Rmask, Gmask, Bmask, Amask);
	if (s == NULL)
		return NULL;
	s->pitch = (Uint16) (((width * depth + 7) / 8 + 3) & ~3);
	s->pixels = calloc((size_t) s->pitch * (height > 0 ? height : 1), 1);
	if (s->pixels == NULL) {
		free(s);
		SDL_SetError("Out of memory");
		return NULL;
	}
	s->own_pixels = 1;
	return s;
}

SDL_Surface *SDL_CreateRGBSurfaceFrom(void *pixels, int width, int height, int depth,
                                      int pitch, Uint32 Rmask, Uint32 Gmask, Uint32 Bmask,
                                      Uint32 Amask)
{
	SDL_Surface *s = new_surface(width, height, depth, Rmask, Gmask, Bmask, Amask);
	if (s == NULL)
		return NULL;
	s->pitch = (Uint16) pitch;
	s->pixels = pixels;
	return s;
}

void SDL_FreeSurface(SDL_Surface *s)
{
	if (s == NULL || s == SDL_GetVideoSurface())
		return;
	if (--s->refcount > 0)
		return;
	if (s->own_pixels)
		free(s->pixels);
	free(s);
}

int SDL_LockSurface(SDL_Surface *s)
{
	return 0;
}

void SDL_UnlockSurface(SDL_Surface *s)
{
}

Uint32 SDL_MapRGB(const SDL_PixelFormat *f, Uint8 r, Uint8 g, Uint8 b)
{
	return SDL_MapRGBA(f, r, g, b, SDL_ALPHA_OPAQUE);
}

Uint32 SDL_MapRGBA(const SDL_PixelFormat *f, Uint8 r, Uint8 g, Uint8 b, Uint8 a)
{
	if (f->palette != NULL) {
		/* The nearest colour. */
		int i, best = 0, best_d = 1 << 30;
		for (i = 0; i < f->palette->ncolors; i++) {
			const SDL_Color *c = &f->palette->colors[i];
			int dr = c->r - r, dg = c->g - g, db = c->b - b;
			int d = dr * dr + dg * dg + db * db;
			if (d < best_d) {
				best_d = d;
				best = i;
			}
		}
		return (Uint32) best;
	}
	return ((Uint32) (r >> f->Rloss) << f->Rshift) | ((Uint32) (g >> f->Gloss) << f->Gshift)
	     | ((Uint32) (b >> f->Bloss) << f->Bshift)
	     | (f->Amask ? (Uint32) (a >> f->Aloss) << f->Ashift : 0);
}

void SDL_GetRGB(Uint32 pixel, const SDL_PixelFormat *f, Uint8 *r, Uint8 *g, Uint8 *b)
{
	if (f->palette != NULL) {
		const SDL_Color *c = &f->palette->colors[pixel % (Uint32) f->palette->ncolors];
		*r = c->r;
		*g = c->g;
		*b = c->b;
		return;
	}
	*r = (Uint8) (((pixel & f->Rmask) >> f->Rshift) << f->Rloss);
	*g = (Uint8) (((pixel & f->Gmask) >> f->Gshift) << f->Gloss);
	*b = (Uint8) (((pixel & f->Bmask) >> f->Bshift) << f->Bloss);
}

int SDL_SetPalette(SDL_Surface *s, int flags, SDL_Color *colors, int first, int n)
{
	int i;
	if (s == NULL || s->format->palette == NULL)
		return 0;
	for (i = 0; i < n && first + i < s->format->palette->ncolors; i++)
		s->format->palette->colors[first + i] = colors[i];
	return 1;
}

int SDL_SetColors(SDL_Surface *s, SDL_Color *colors, int first, int n)
{
	return SDL_SetPalette(s, SDL_LOGPAL | SDL_PHYSPAL, colors, first, n);
}

static Uint32 get_pixel(const SDL_Surface *s, int x, int y)
{
	const Uint8 *row = (const Uint8 *) s->pixels + (size_t) y * s->pitch;
	switch (s->format->BitsPerPixel) {
	case 1:
		return (row[x >> 3] >> (7 - (x & 7))) & 1;
	case 8:
		return row[x];
	default:
		return ((const Uint32 *) row)[x];
	}
}

static void put_pixel(SDL_Surface *s, int x, int y, Uint32 v)
{
	Uint8 *row = (Uint8 *) s->pixels + (size_t) y * s->pitch;
	switch (s->format->BitsPerPixel) {
	case 1:
		if (v & 1)
			row[x >> 3] |= (Uint8) (0x80 >> (x & 7));
		else
			row[x >> 3] &= (Uint8) ~(0x80 >> (x & 7));
		break;
	case 8:
		row[x] = (Uint8) v;
		break;
	default:
		((Uint32 *) row)[x] = v;
		break;
	}
}

/* Clips the rectangle (x, y, w, h) to the surface's clip rectangle. */
static int clip(const SDL_Surface *s, int *x, int *y, int *w, int *h, int *sx, int *sy)
{
	int cx0 = s->clip_rect.x, cy0 = s->clip_rect.y;
	int cx1 = cx0 + s->clip_rect.w, cy1 = cy0 + s->clip_rect.h;
	if (*x < cx0) {
		*w -= cx0 - *x;
		if (sx)
			*sx += cx0 - *x;
		*x = cx0;
	}
	if (*y < cy0) {
		*h -= cy0 - *y;
		if (sy)
			*sy += cy0 - *y;
		*y = cy0;
	}
	if (*x + *w > cx1)
		*w = cx1 - *x;
	if (*y + *h > cy1)
		*h = cy1 - *y;
	return *w > 0 && *h > 0;
}

int SDL_FillRect(SDL_Surface *dst, SDL_Rect *r, Uint32 color)
{
	int x, y, w, h, i, j;
	if (dst == NULL)
		return -1;
	if (r == NULL) {
		x = 0;
		y = 0;
		w = dst->w;
		h = dst->h;
	} else {
		x = r->x;
		y = r->y;
		w = r->w;
		h = r->h;
	}
	if (!clip(dst, &x, &y, &w, &h, NULL, NULL))
		return 0;
	if (dst->format->BitsPerPixel == 32) {
		for (j = 0; j < h; j++) {
			Uint32 *p = (Uint32 *) ((Uint8 *) dst->pixels + (size_t) (y + j) * dst->pitch) + x;
			for (i = 0; i < w; i++)
				p[i] = color;
		}
	} else {
		for (j = 0; j < h; j++)
			for (i = 0; i < w; i++)
				put_pixel(dst, x + i, y + j, color);
	}
	bmtrs80_screen_touched(dst);
	return 0;
}

/* A source pixel in the destination's format. */
static Uint32 convert_pixel(const SDL_Surface *src, Uint32 v, const SDL_Surface *dst)
{
	Uint8 r, g, b;
	if (src->format->palette != NULL && dst->format->palette != NULL)
		return v;
	if (src->format->palette == NULL && dst->format->palette == NULL
	    && src->format->Rmask == dst->format->Rmask && src->format->Gmask == dst->format->Gmask
	    && src->format->Bmask == dst->format->Bmask)
		return v;
	SDL_GetRGB(v, src->format, &r, &g, &b);
	return SDL_MapRGB(dst->format, r, g, b);
}

int SDL_BlitSurface(SDL_Surface *src, SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect)
{
	int sx, sy, w, h, dx, dy, i, j;
	if (src == NULL || dst == NULL)
		return -1;
	if (srcrect != NULL) {
		sx = srcrect->x;
		sy = srcrect->y;
		w = srcrect->w;
		h = srcrect->h;
	} else {
		sx = 0;
		sy = 0;
		w = src->w;
		h = src->h;
	}
	/* The source rectangle, clipped to the source. */
	if (sx < 0) {
		w += sx;
		sx = 0;
	}
	if (sy < 0) {
		h += sy;
		sy = 0;
	}
	if (sx + w > src->w)
		w = src->w - sx;
	if (sy + h > src->h)
		h = src->h - sy;
	dx = dstrect != NULL ? dstrect->x : 0;
	dy = dstrect != NULL ? dstrect->y : 0;
	if (!clip(dst, &dx, &dy, &w, &h, &sx, &sy)) {
		if (dstrect != NULL) {
			dstrect->w = 0;
			dstrect->h = 0;
		}
		return 0;
	}
	if (src->format->BitsPerPixel == 1 && dst->format->BitsPerPixel == 32) {
		/* SDLTRS's characters: two colours. */
		Uint32 c0 = convert_pixel(src, 0, dst), c1 = convert_pixel(src, 1, dst);
		for (j = 0; j < h; j++) {
			const Uint8 *s = (const Uint8 *) src->pixels + (size_t) (sy + j) * src->pitch;
			Uint32 *d = (Uint32 *) ((Uint8 *) dst->pixels + (size_t) (dy + j) * dst->pitch) + dx;
			for (i = 0; i < w; i++) {
				int x = sx + i;
				d[i] = (s[x >> 3] >> (7 - (x & 7))) & 1 ? c1 : c0;
			}
		}
	} else if (src->format->BitsPerPixel == 32 && dst->format->BitsPerPixel == 32
	           && convert_pixel(src, 0x00123456, dst) == 0x00123456) {
		for (j = 0; j < h; j++)
			memmove((Uint32 *) ((Uint8 *) dst->pixels + (size_t) (dy + j) * dst->pitch) + dx,
			        (const Uint32 *) ((const Uint8 *) src->pixels
			                          + (size_t) (sy + j) * src->pitch) + sx,
			        (size_t) w * 4);
	} else {
		for (j = 0; j < h; j++)
			for (i = 0; i < w; i++)
				put_pixel(dst, dx + i, dy + j,
				          convert_pixel(src, get_pixel(src, sx + i, sy + j), dst));
	}
	if (dstrect != NULL) {
		dstrect->x = (Sint16) dx;
		dstrect->y = (Sint16) dy;
		dstrect->w = (Uint16) w;
		dstrect->h = (Uint16) h;
	}
	bmtrs80_screen_touched(dst);
	return 0;
}

SDL_Surface *SDL_ConvertSurface(SDL_Surface *src, SDL_PixelFormat *fmt, Uint32 flags)
{
	SDL_Surface *s = SDL_CreateRGBSurface(flags, src->w, src->h, fmt->BitsPerPixel, fmt->Rmask,
	                                      fmt->Gmask, fmt->Bmask, fmt->Amask);
	if (s == NULL)
		return NULL;
	if (fmt->palette != NULL)
		SDL_SetPalette(s, SDL_LOGPAL, fmt->palette->colors, 0, fmt->palette->ncolors);
	SDL_BlitSurface(src, NULL, s, NULL);
	return s;
}

/* ---- The screen ---------------------------------------------------------- */

static SDL_Surface *screen;

SDL_Surface *SDL_SetVideoMode(int width, int height, int bpp, Uint32 flags)
{
	if (width > BMTRS80_FB_W || height > BMTRS80_FB_H) {
		printf("BMTRS80: SDLTRS's screen %dx%d is bigger than %dx%d\n", width, height,
		       BMTRS80_FB_W, BMTRS80_FB_H);
		if (width > BMTRS80_FB_W)
			width = BMTRS80_FB_W;
		if (height > BMTRS80_FB_H)
			height = BMTRS80_FB_H;
	}
	if (screen != NULL && (screen->w != width || screen->h != height)) {
		free(screen->pixels);
		free(screen);
		screen = NULL;
	}
	if (screen == NULL) {
		screen = SDL_CreateRGBSurface(SDL_SWSURFACE, width, height, 32, 0x00ff0000,
		                              0x0000ff00, 0x000000ff, 0);
		if (screen == NULL)
			return NULL;
		screen->refcount = 1 << 30;
	}
	bmtrs80_screen_resized(screen);
	return screen;
}

SDL_Surface *SDL_GetVideoSurface(void)
{
	return screen;
}

void SDL_UpdateRect(SDL_Surface *s, Sint32 x, Sint32 y, Uint32 w, Uint32 h)
{
	if (s == screen)
		bmtrs80_screen_updated();
}

void SDL_UpdateRects(SDL_Surface *s, int n, SDL_Rect *rects)
{
	if (s == screen && n > 0)
		bmtrs80_screen_updated();
}

int SDL_Flip(SDL_Surface *s)
{
	SDL_UpdateRect(s, 0, 0, 0, 0);
	return 0;
}

/* A screenshot (SDLTRS's "Save screenshot"): a 24 bit BMP file. */
int SDL_SaveBMP(SDL_Surface *s, const char *file)
{
	FILE *f;
	int x, y, row = (s->w * 3 + 3) & ~3;
	unsigned size = 54 + (unsigned) row * s->h;
	Uint8 head[54] = { 'B', 'M' };
	if ((f = fopen(file, "wb")) == NULL)
		return SDL_SetError("Cannot write %s", file);
#define PUT32(p, v) ((p)[0] = (Uint8) (v), (p)[1] = (Uint8) ((v) >> 8), \
                     (p)[2] = (Uint8) ((v) >> 16), (p)[3] = (Uint8) ((v) >> 24))
	PUT32(head + 2, size);
	PUT32(head + 10, 54);
	PUT32(head + 14, 40);
	PUT32(head + 18, s->w);
	PUT32(head + 22, s->h);
	head[26] = 1;
	head[28] = 24;
	fwrite(head, 1, sizeof head, f);
	for (y = s->h - 1; y >= 0; y--) {
		Uint8 line[BMTRS80_FB_W * 3 + 4] = { 0 };
		for (x = 0; x < s->w && x < BMTRS80_FB_W; x++) {
			Uint8 r, g, b;
			SDL_GetRGB(get_pixel(s, x, y), s->format, &r, &g, &b);
			line[x * 3] = b;
			line[x * 3 + 1] = g;
			line[x * 3 + 2] = r;
		}
		fwrite(line, 1, (size_t) row, f);
	}
	fclose(f);
	return 0;
}

void SDL_WM_SetCaption(const char *title, const char *icon)
{
}

int SDL_ShowCursor(int toggle)
{
	return SDL_DISABLE;
}

SDL_GrabMode SDL_WM_GrabInput(SDL_GrabMode mode)
{
	return SDL_GRAB_ON;
}

/* ---- Events -------------------------------------------------------------- */

#define QUEUE 128
static SDL_Event queue[QUEUE];
static unsigned q_head, q_tail;
static SDLMod mod_state;
static int mouse_x, mouse_y;
static Uint8 mouse_buttons;

int SDL_PushEvent(SDL_Event *e)
{
	if (q_tail - q_head >= QUEUE)
		return -1;
	queue[q_tail++ % QUEUE] = *e;
	return 0;
}

static int pop(SDL_Event *e)
{
	if (q_head == q_tail)
		return 0;
	if (e != NULL)
		*e = queue[q_head % QUEUE];
	q_head++;
	return 1;
}

void bmtrs80_events_clear(void)
{
	q_head = q_tail;
}

void SDL_PumpEvents(void)
{
	bmtrs80_poll(FALSE);
}

int SDL_PollEvent(SDL_Event *e)
{
	/* SDLTRS asks once a TRS-80 timer tick, then until it gets none: the
	   hooks run when the queue is empty. */
	if (q_head == q_tail)
		bmtrs80_poll(TRUE);
	return pop(e);
}

int SDL_WaitEvent(SDL_Event *e)
{
	/* SDLTRS's own menus and pause wait here. */
	while (q_head == q_tail) {
		bmtrs80_poll(FALSE);
		if (q_head == q_tail)
			bmtrs80_wait();
	}
	return pop(e);
}

int SDL_PeepEvents(SDL_Event *events, int n, SDL_eventaction action, Uint32 mask)
{
	int count = 0;
	unsigned i;
	if (action == SDL_ADDEVENT) {
		for (count = 0; count < n; count++)
			if (SDL_PushEvent(&events[count]) != 0)
				break;
		return count;
	}
	for (i = q_head; i != q_tail && count < n; i++) {
		if (mask & SDL_EVENTMASK(queue[i % QUEUE].type)) {
			if (events != NULL)
				events[count] = queue[i % QUEUE];
			count++;
		}
	}
	if (action == SDL_GETEVENT && count > 0) {
		/* Takes them out, keeping the others in order. */
		unsigned j, w = q_head;
		for (j = q_head; j != q_tail; j++)
			if (!(mask & SDL_EVENTMASK(queue[j % QUEUE].type)))
				queue[w++ % QUEUE] = queue[j % QUEUE];
		q_tail = w;
	}
	return count;
}

Uint8 SDL_EventState(Uint8 type, int state)
{
	return SDL_ENABLE;
}

SDLMod SDL_GetModState(void)
{
	return mod_state;
}

void SDL_SetModState(SDLMod m)
{
	mod_state = m;
}

int SDL_EnableUNICODE(int enable)
{
	return 1;
}

int SDL_EnableKeyRepeat(int delay, int interval)
{
	return 0;
}

Uint8 *SDL_GetKeyState(int *numkeys)
{
	static Uint8 keys[SDLK_LAST];
	if (numkeys)
		*numkeys = SDLK_LAST;
	return keys;
}

/* USB HID usages (keyboard page) to SDL 1.2 keys, and the characters an
   American keyboard gives, without and with Shift. */
struct key {
	Uint16 sym;
	char plain, shifted;
};

static const struct key usb_keys[0xe8] = {
	[0x04] = { SDLK_a, 'a', 'A' }, [0x05] = { SDLK_b, 'b', 'B' },
	[0x06] = { SDLK_c, 'c', 'C' }, [0x07] = { SDLK_d, 'd', 'D' },
	[0x08] = { SDLK_e, 'e', 'E' }, [0x09] = { SDLK_f, 'f', 'F' },
	[0x0a] = { SDLK_g, 'g', 'G' }, [0x0b] = { SDLK_h, 'h', 'H' },
	[0x0c] = { SDLK_i, 'i', 'I' }, [0x0d] = { SDLK_j, 'j', 'J' },
	[0x0e] = { SDLK_k, 'k', 'K' }, [0x0f] = { SDLK_l, 'l', 'L' },
	[0x10] = { SDLK_m, 'm', 'M' }, [0x11] = { SDLK_n, 'n', 'N' },
	[0x12] = { SDLK_o, 'o', 'O' }, [0x13] = { SDLK_p, 'p', 'P' },
	[0x14] = { SDLK_q, 'q', 'Q' }, [0x15] = { SDLK_r, 'r', 'R' },
	[0x16] = { SDLK_s, 's', 'S' }, [0x17] = { SDLK_t, 't', 'T' },
	[0x18] = { SDLK_u, 'u', 'U' }, [0x19] = { SDLK_v, 'v', 'V' },
	[0x1a] = { SDLK_w, 'w', 'W' }, [0x1b] = { SDLK_x, 'x', 'X' },
	[0x1c] = { SDLK_y, 'y', 'Y' }, [0x1d] = { SDLK_z, 'z', 'Z' },
	[0x1e] = { SDLK_1, '1', '!' }, [0x1f] = { SDLK_2, '2', '@' },
	[0x20] = { SDLK_3, '3', '#' }, [0x21] = { SDLK_4, '4', '$' },
	[0x22] = { SDLK_5, '5', '%' }, [0x23] = { SDLK_6, '6', '^' },
	[0x24] = { SDLK_7, '7', '&' }, [0x25] = { SDLK_8, '8', '*' },
	[0x26] = { SDLK_9, '9', '(' }, [0x27] = { SDLK_0, '0', ')' },
	[0x28] = { SDLK_RETURN, '\r', '\r' }, [0x29] = { SDLK_ESCAPE, 27, 27 },
	[0x2a] = { SDLK_BACKSPACE, 8, 8 }, [0x2b] = { SDLK_TAB, 9, 9 },
	[0x2c] = { SDLK_SPACE, ' ', ' ' }, [0x2d] = { SDLK_MINUS, '-', '_' },
	[0x2e] = { SDLK_EQUALS, '=', '+' }, [0x2f] = { SDLK_LEFTBRACKET, '[', '{' },
	[0x30] = { SDLK_RIGHTBRACKET, ']', '}' }, [0x31] = { SDLK_BACKSLASH, '\\', '|' },
	[0x32] = { SDLK_BACKSLASH, '\\', '|' }, [0x33] = { SDLK_SEMICOLON, ';', ':' },
	[0x34] = { SDLK_QUOTE, '\'', '"' }, [0x35] = { SDLK_BACKQUOTE, '`', '~' },
	[0x36] = { SDLK_COMMA, ',', '<' }, [0x37] = { SDLK_PERIOD, '.', '>' },
	[0x38] = { SDLK_SLASH, '/', '?' }, [0x39] = { SDLK_CAPSLOCK, 0, 0 },
	[0x3a] = { SDLK_F1, 0, 0 }, [0x3b] = { SDLK_F2, 0, 0 },
	[0x3c] = { SDLK_F3, 0, 0 }, [0x3d] = { SDLK_F4, 0, 0 },
	[0x3e] = { SDLK_F5, 0, 0 }, [0x3f] = { SDLK_F6, 0, 0 },
	[0x40] = { SDLK_F7, 0, 0 }, [0x41] = { SDLK_F8, 0, 0 },
	[0x42] = { SDLK_F9, 0, 0 }, [0x43] = { SDLK_F10, 0, 0 },
	[0x44] = { SDLK_F11, 0, 0 }, [0x45] = { SDLK_F12, 0, 0 },
	[0x46] = { SDLK_PRINT, 0, 0 }, [0x47] = { SDLK_SCROLLOCK, 0, 0 },
	[0x48] = { SDLK_PAUSE, 0, 0 }, [0x49] = { SDLK_INSERT, 0, 0 },
	[0x4a] = { SDLK_HOME, 0, 0 }, [0x4b] = { SDLK_PAGEUP, 0, 0 },
	[0x4c] = { SDLK_DELETE, 127, 127 }, [0x4d] = { SDLK_END, 0, 0 },
	[0x4e] = { SDLK_PAGEDOWN, 0, 0 }, [0x4f] = { SDLK_RIGHT, 0, 0 },
	[0x50] = { SDLK_LEFT, 0, 0 }, [0x51] = { SDLK_DOWN, 0, 0 },
	[0x52] = { SDLK_UP, 0, 0 }, [0x53] = { SDLK_NUMLOCK, 0, 0 },
	[0x54] = { SDLK_KP_DIVIDE, '/', '/' }, [0x55] = { SDLK_KP_MULTIPLY, '*', '*' },
	[0x56] = { SDLK_KP_MINUS, '-', '-' }, [0x57] = { SDLK_KP_PLUS, '+', '+' },
	[0x58] = { SDLK_KP_ENTER, '\r', '\r' }, [0x59] = { SDLK_KP1, '1', '1' },
	[0x5a] = { SDLK_KP2, '2', '2' }, [0x5b] = { SDLK_KP3, '3', '3' },
	[0x5c] = { SDLK_KP4, '4', '4' }, [0x5d] = { SDLK_KP5, '5', '5' },
	[0x5e] = { SDLK_KP6, '6', '6' }, [0x5f] = { SDLK_KP7, '7', '7' },
	[0x60] = { SDLK_KP8, '8', '8' }, [0x61] = { SDLK_KP9, '9', '9' },
	[0x62] = { SDLK_KP0, '0', '0' }, [0x63] = { SDLK_KP_PERIOD, '.', '.' },
	[0x64] = { SDLK_BACKSLASH, '\\', '|' }, [0x65] = { SDLK_MENU, 0, 0 },
	[0x66] = { SDLK_POWER, 0, 0 }, [0x67] = { SDLK_KP_EQUALS, '=', '=' },
	[0xe0] = { SDLK_LCTRL, 0, 0 }, [0xe1] = { SDLK_LSHIFT, 0, 0 },
	[0xe2] = { SDLK_LALT, 0, 0 }, [0xe3] = { SDLK_LSUPER, 0, 0 },
	[0xe4] = { SDLK_RCTRL, 0, 0 }, [0xe5] = { SDLK_RSHIFT, 0, 0 },
	[0xe6] = { SDLK_RALT, 0, 0 }, [0xe7] = { SDLK_RSUPER, 0, 0 },
};

static SDLMod modifier_of(int usage)
{
	switch (usage) {
	case 0xe0: return KMOD_LCTRL;
	case 0xe1: return KMOD_LSHIFT;
	case 0xe2: return KMOD_LALT;
	case 0xe3: return KMOD_LMETA;
	case 0xe4: return KMOD_RCTRL;
	case 0xe5: return KMOD_RSHIFT;
	case 0xe6: return KMOD_RALT;
	case 0xe7: return KMOD_RMETA;
	}
	return KMOD_NONE;
}

int bmtrs80_sdl_key(int usage, int pressed)
{
	SDL_Event e;
	const struct key *k;
	SDLMod m;
	if (usage <= 0 || usage >= (int) (sizeof usb_keys / sizeof usb_keys[0]))
		return 0;
	k = &usb_keys[usage];
	if (k->sym == SDLK_UNKNOWN)
		return 0;
	m = modifier_of(usage);
	if (m != KMOD_NONE)
		mod_state = pressed ? (SDLMod) (mod_state | m) : (SDLMod) (mod_state & ~m);
	if (usage == 0x39 && pressed)
		mod_state = (SDLMod) (mod_state ^ KMOD_CAPS);
	if (usage == 0x53 && pressed)
		mod_state = (SDLMod) (mod_state ^ KMOD_NUM);
	memset(&e, 0, sizeof e);
	e.key.type = pressed ? SDL_KEYDOWN : SDL_KEYUP;
	e.key.state = pressed ? SDL_PRESSED : SDL_RELEASED;
	e.key.keysym.scancode = (Uint8) usage;
	e.key.keysym.sym = (SDLKey) k->sym;
	e.key.keysym.mod = mod_state;
	if (pressed) {
		char c = (mod_state & KMOD_SHIFT) ? k->shifted : k->plain;
		if ((mod_state & KMOD_CAPS) && c >= 'a' && c <= 'z')
			c = (char) (c - 'a' + 'A');
		else if ((mod_state & KMOD_CAPS) && c >= 'A' && c <= 'Z' && k->sym >= SDLK_a
		         && k->sym <= SDLK_z)
			c = (char) (c - 'A' + 'a');
		if ((mod_state & KMOD_CTRL) && c >= 'a' && c <= 'z')
			c = (char) (c - 'a' + 1);
		e.key.keysym.unicode = (Uint8) c;
	}
	return SDL_PushEvent(&e) == 0;
}

void bmtrs80_sdl_mouse(int dx, int dy, int buttons)
{
	SDL_Event e;
	int b;
	SDL_Surface *s = screen;
	int w = s ? s->w : BMTRS80_FB_W, h = s ? s->h : BMTRS80_FB_H;
	if (dx != 0 || dy != 0) {
		mouse_x += dx;
		mouse_y += dy;
		if (mouse_x < 0)
			mouse_x = 0;
		if (mouse_y < 0)
			mouse_y = 0;
		if (mouse_x >= w)
			mouse_x = w - 1;
		if (mouse_y >= h)
			mouse_y = h - 1;
		memset(&e, 0, sizeof e);
		e.motion.type = SDL_MOUSEMOTION;
		e.motion.state = mouse_buttons;
		e.motion.x = (Uint16) mouse_x;
		e.motion.y = (Uint16) mouse_y;
		e.motion.xrel = (Sint16) dx;
		e.motion.yrel = (Sint16) dy;
		SDL_PushEvent(&e);
	}
	/* host buttons: bit 0 left, 1 right, 2 middle */
	for (b = 0; b < 3; b++) {
		static const Uint8 sdl_button[3] = { SDL_BUTTON_LEFT, SDL_BUTTON_RIGHT,
		                                     SDL_BUTTON_MIDDLE };
		Uint8 mask = (Uint8) SDL_BUTTON(sdl_button[b]);
		int down = (buttons >> b) & 1, was = (mouse_buttons & mask) != 0;
		if (down == was)
			continue;
		mouse_buttons = down ? (Uint8) (mouse_buttons | mask) : (Uint8) (mouse_buttons & ~mask);
		memset(&e, 0, sizeof e);
		e.button.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
		e.button.button = sdl_button[b];
		e.button.state = down ? SDL_PRESSED : SDL_RELEASED;
		e.button.x = (Uint16) mouse_x;
		e.button.y = (Uint16) mouse_y;
		SDL_PushEvent(&e);
	}
}

Uint8 SDL_GetMouseState(int *x, int *y)
{
	if (x)
		*x = mouse_x;
	if (y)
		*y = mouse_y;
	return mouse_buttons;
}

void SDL_WarpMouse(Uint16 x, Uint16 y)
{
	mouse_x = x;
	mouse_y = y;
}

/* ---- Joysticks ----------------------------------------------------------- */

/* The Pi's gamepads and GPIO joysticks go to SDLTRS's emulated joystick
   through input.c, not SDL's joystick events. */
int SDL_NumJoysticks(void)
{
	return 0;
}

const char *SDL_JoystickName(int index)
{
	return NULL;
}

SDL_Joystick *SDL_JoystickOpen(int index)
{
	return NULL;
}

void SDL_JoystickClose(SDL_Joystick *j)
{
}

/* ---- Time -------------------------------------------------------------- */

/* SDLTRS keeps to real time by waiting a whole number of milliseconds a
   timer tick (trs_timer_sync_with_host(): 1000 / timer_hz, 16 for a
   Model 4's 60 Hz, 33 for 30 Hz, 25 for a Model I's 40 Hz), which made a
   Model 4 run 4% fast. Its clock runs slow by as much here, so a tick
   takes as long as it should: 16 of these milliseconds are 16.67 real
   ones. */
extern int timer_hz;   /* trs_interrupt.c */

Uint32 SDL_GetTicks(void)
{
	static double base_time, base_ticks, scale = 1.0;
	static int scale_hz;
	double now = host_time();
	if (timer_hz != scale_hz && timer_hz > 0) {
		base_ticks += (now - base_time) * 1000.0 * scale;
		base_time = now;
		scale_hz = timer_hz;
		scale = (double) (1000 / timer_hz) / (1000.0 / timer_hz);
	}
	return (Uint32) (base_ticks + (now - base_time) * 1000.0 * scale);
}

void SDL_Delay(Uint32 ms)
{
	bmtrs80_delay(ms);
}

/* ---- Sound -------------------------------------------------------------- */

static SDL_AudioSpec spec;
static int audio_open, audio_paused = 1;

int SDL_OpenAudio(SDL_AudioSpec *desired, SDL_AudioSpec *obtained)
{
	spec = *desired;
	if (spec.format != AUDIO_S16 && spec.format != AUDIO_U8)
		return SDL_SetError("BMTRS80: sound format 0x%x", spec.format);
	spec.silence = spec.format == AUDIO_U8 ? 0x80 : 0;
	desired->silence = spec.silence;
	spec.size = (Uint32) spec.samples * spec.channels * (spec.format == AUDIO_U8 ? 1 : 2);
	desired->size = spec.size;
	if (obtained)
		*obtained = spec;
	audio_open = 1;
	audio_paused = 1;
	return 0;
}

void SDL_PauseAudio(int pause_on)
{
	audio_paused = pause_on;
}

void SDL_CloseAudio(void)
{
	audio_open = 0;
}

void SDL_LockAudio(void)
{
}

void SDL_UnlockAudio(void)
{
}

/* SDLTRS's sound: its rate and channels, or FALSE if none is playing. */
int bmtrs80_sdl_audio(int *rate, int *channels)
{
	if (!audio_open || audio_paused || spec.callback == NULL)
		return FALSE;
	*rate = spec.freq;
	*channels = spec.channels;
	return TRUE;
}

/* Fills OUT with FRAMES frames of SDLTRS's sound, as 16 bit samples. */
void bmtrs80_sdl_audio_pull(int16_t *out, int frames)
{
	int n = frames * spec.channels, i;
	if (spec.format == AUDIO_S16) {
		spec.callback(spec.userdata, (Uint8 *) out, n * 2);
		return;
	}
	{
		Uint8 tmp[4096];
		int done = 0;
		while (done < n) {
			int chunk = n - done > (int) sizeof tmp ? (int) sizeof tmp : n - done;
			spec.callback(spec.userdata, tmp, chunk);
			for (i = 0; i < chunk; i++)
				out[done + i] = (int16_t) ((tmp[i] - 128) << 8);
			done += chunk;
		}
	}
}
