/*
 * SDL.h - the part of SDL 1.2 that SDLTRS uses, for BMTRS80.
 *
 * SDLTRS (third_party/sdltrs) draws the TRS-80's screen, reads the
 * keyboard and plays its sound through SDL. There is no SDL on the Pi, so
 * BMTRS80 compiles SDLTRS's unmodified sources against this header, and
 * src/port/sdl_shim.c does what SDL would: software surfaces (the screen is
 * one, copied to the display by screen.c), the events made from the Pi's
 * USB keyboard and mouse, the clock and the sound callback.
 *
 * Only what SDLTRS's SDL 1.2 build without X (-DNOX) needs is here, with
 * SDL 1.2's names and values. SDL_types.h, SDL_joystick.h and the others
 * SDLTRS includes are in this folder too and include this one.
 *
 * This file is part of BMTRS80, a bare metal TRS-80 emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMTRS80_SDL_H_
#define BMTRS80_SDL_H_

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint8_t Uint8;
typedef int8_t Sint8;
typedef uint16_t Uint16;
typedef int16_t Sint16;
typedef uint32_t Uint32;
typedef int32_t Sint32;
typedef uint64_t Uint64;
typedef int64_t Sint64;

typedef enum { SDL_FALSE = 0, SDL_TRUE = 1 } SDL_bool;

#define SDL_PRIu64 "llu"

#define SDL_memcpy memcpy
#define SDL_memset memset

/* ---- Initialising ----------------------------------------------------- */

#define SDL_INIT_TIMER    0x00000001
#define SDL_INIT_AUDIO    0x00000010
#define SDL_INIT_VIDEO    0x00000020
#define SDL_INIT_JOYSTICK 0x00000200

int SDL_Init(Uint32 flags);
int SDL_InitSubSystem(Uint32 flags);
void SDL_Quit(void);
char *SDL_GetError(void);
int SDL_SetError(const char *fmt, ...);

/* ---- Surfaces ---------------------------------------------------------- */

typedef struct SDL_Color {
	Uint8 r, g, b, unused;
} SDL_Color;

typedef struct SDL_Palette {
	int ncolors;
	SDL_Color *colors;
} SDL_Palette;

typedef struct SDL_PixelFormat {
	SDL_Palette *palette;
	Uint8 BitsPerPixel, BytesPerPixel;
	Uint8 Rloss, Gloss, Bloss, Aloss;
	Uint8 Rshift, Gshift, Bshift, Ashift;
	Uint32 Rmask, Gmask, Bmask, Amask;
	Uint32 colorkey;
	Uint8 alpha;
} SDL_PixelFormat;

typedef struct SDL_Rect {
	Sint16 x, y;
	Uint16 w, h;
} SDL_Rect;

typedef struct SDL_Surface {
	Uint32 flags;
	SDL_PixelFormat *format;
	int w, h;
	Uint16 pitch;
	void *pixels;
	SDL_Rect clip_rect;
	int refcount;
	/* sdl_shim.c's own */
	int own_pixels;
	SDL_PixelFormat format_store;
	SDL_Palette palette_store;
	SDL_Color colors_store[256];
} SDL_Surface;

#define SDL_SWSURFACE  0x00000000
#define SDL_HWSURFACE  0x00000001
#define SDL_ANYFORMAT  0x10000000
#define SDL_HWPALETTE  0x20000000
#define SDL_DOUBLEBUF  0x40000000
#define SDL_FULLSCREEN 0x80000000
#define SDL_RESIZABLE  0x00000010
#define SDL_NOFRAME    0x00000020

#define SDL_LOGPAL 0x01
#define SDL_PHYSPAL 0x02

#define SDL_MUSTLOCK(surface) 0
#define SDL_ALPHA_OPAQUE 255

SDL_Surface *SDL_SetVideoMode(int width, int height, int bpp, Uint32 flags);
SDL_Surface *SDL_GetVideoSurface(void);
SDL_Surface *SDL_CreateRGBSurface(Uint32 flags, int width, int height, int depth,
                                  Uint32 Rmask, Uint32 Gmask, Uint32 Bmask, Uint32 Amask);
SDL_Surface *SDL_CreateRGBSurfaceFrom(void *pixels, int width, int height, int depth,
                                      int pitch, Uint32 Rmask, Uint32 Gmask, Uint32 Bmask,
                                      Uint32 Amask);
SDL_Surface *SDL_ConvertSurface(SDL_Surface *src, SDL_PixelFormat *fmt, Uint32 flags);
void SDL_FreeSurface(SDL_Surface *surface);
int SDL_LockSurface(SDL_Surface *surface);
void SDL_UnlockSurface(SDL_Surface *surface);
int SDL_FillRect(SDL_Surface *dst, SDL_Rect *dstrect, Uint32 color);
int SDL_BlitSurface(SDL_Surface *src, SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect);
#define SDL_UpperBlit SDL_BlitSurface
Uint32 SDL_MapRGB(const SDL_PixelFormat *format, Uint8 r, Uint8 g, Uint8 b);
Uint32 SDL_MapRGBA(const SDL_PixelFormat *format, Uint8 r, Uint8 g, Uint8 b, Uint8 a);
void SDL_GetRGB(Uint32 pixel, const SDL_PixelFormat *fmt, Uint8 *r, Uint8 *g, Uint8 *b);
int SDL_SetPalette(SDL_Surface *surface, int flags, SDL_Color *colors, int firstcolor,
                   int ncolors);
int SDL_SetColors(SDL_Surface *surface, SDL_Color *colors, int firstcolor, int ncolors);
void SDL_UpdateRect(SDL_Surface *screen, Sint32 x, Sint32 y, Uint32 w, Uint32 h);
void SDL_UpdateRects(SDL_Surface *screen, int numrects, SDL_Rect *rects);
int SDL_Flip(SDL_Surface *screen);
int SDL_SaveBMP(SDL_Surface *surface, const char *file);
void SDL_WM_SetCaption(const char *title, const char *icon);
int SDL_ShowCursor(int toggle);

#define SDL_QUERY   -1
#define SDL_IGNORE   0
#define SDL_DISABLE  0
#define SDL_ENABLE   1

typedef enum { SDL_GRAB_QUERY = -1, SDL_GRAB_OFF = 0, SDL_GRAB_ON = 1 } SDL_GrabMode;
SDL_GrabMode SDL_WM_GrabInput(SDL_GrabMode mode);

/* ---- Keyboard ---------------------------------------------------------- */

typedef enum {
	SDLK_UNKNOWN = 0,
	SDLK_FIRST = 0,
	SDLK_BACKSPACE = 8,
	SDLK_TAB = 9,
	SDLK_CLEAR = 12,
	SDLK_RETURN = 13,
	SDLK_PAUSE = 19,
	SDLK_ESCAPE = 27,
	SDLK_SPACE = 32,
	SDLK_EXCLAIM = 33,
	SDLK_QUOTEDBL = 34,
	SDLK_HASH = 35,
	SDLK_DOLLAR = 36,
	SDLK_AMPERSAND = 38,
	SDLK_QUOTE = 39,
	SDLK_LEFTPAREN = 40,
	SDLK_RIGHTPAREN = 41,
	SDLK_ASTERISK = 42,
	SDLK_PLUS = 43,
	SDLK_COMMA = 44,
	SDLK_MINUS = 45,
	SDLK_PERIOD = 46,
	SDLK_SLASH = 47,
	SDLK_0 = 48, SDLK_1, SDLK_2, SDLK_3, SDLK_4, SDLK_5, SDLK_6, SDLK_7, SDLK_8, SDLK_9,
	SDLK_COLON = 58,
	SDLK_SEMICOLON = 59,
	SDLK_LESS = 60,
	SDLK_EQUALS = 61,
	SDLK_GREATER = 62,
	SDLK_QUESTION = 63,
	SDLK_AT = 64,
	SDLK_LEFTBRACKET = 91,
	SDLK_BACKSLASH = 92,
	SDLK_RIGHTBRACKET = 93,
	SDLK_CARET = 94,
	SDLK_UNDERSCORE = 95,
	SDLK_BACKQUOTE = 96,
	SDLK_a = 97, SDLK_b, SDLK_c, SDLK_d, SDLK_e, SDLK_f, SDLK_g, SDLK_h, SDLK_i,
	SDLK_j, SDLK_k, SDLK_l, SDLK_m, SDLK_n, SDLK_o, SDLK_p, SDLK_q, SDLK_r, SDLK_s,
	SDLK_t, SDLK_u, SDLK_v, SDLK_w, SDLK_x, SDLK_y, SDLK_z,
	SDLK_DELETE = 127,
	SDLK_KP0 = 256, SDLK_KP1, SDLK_KP2, SDLK_KP3, SDLK_KP4, SDLK_KP5, SDLK_KP6,
	SDLK_KP7, SDLK_KP8, SDLK_KP9,
	SDLK_KP_PERIOD = 266,
	SDLK_KP_DIVIDE = 267,
	SDLK_KP_MULTIPLY = 268,
	SDLK_KP_MINUS = 269,
	SDLK_KP_PLUS = 270,
	SDLK_KP_ENTER = 271,
	SDLK_KP_EQUALS = 272,
	SDLK_UP = 273,
	SDLK_DOWN = 274,
	SDLK_RIGHT = 275,
	SDLK_LEFT = 276,
	SDLK_INSERT = 277,
	SDLK_HOME = 278,
	SDLK_END = 279,
	SDLK_PAGEUP = 280,
	SDLK_PAGEDOWN = 281,
	SDLK_F1 = 282, SDLK_F2, SDLK_F3, SDLK_F4, SDLK_F5, SDLK_F6, SDLK_F7, SDLK_F8,
	SDLK_F9, SDLK_F10, SDLK_F11, SDLK_F12, SDLK_F13, SDLK_F14, SDLK_F15,
	SDLK_NUMLOCK = 300,
	SDLK_CAPSLOCK = 301,
	SDLK_SCROLLOCK = 302,
	SDLK_RSHIFT = 303,
	SDLK_LSHIFT = 304,
	SDLK_RCTRL = 305,
	SDLK_LCTRL = 306,
	SDLK_RALT = 307,
	SDLK_LALT = 308,
	SDLK_RMETA = 309,
	SDLK_LMETA = 310,
	SDLK_LSUPER = 311,
	SDLK_RSUPER = 312,
	SDLK_MODE = 313,
	SDLK_COMPOSE = 314,
	SDLK_HELP = 315,
	SDLK_PRINT = 316,
	SDLK_SYSREQ = 317,
	SDLK_BREAK = 318,
	SDLK_MENU = 319,
	SDLK_POWER = 320,
	SDLK_EURO = 321,
	SDLK_UNDO = 322,
	SDLK_LAST
} SDLKey;

typedef enum {
	KMOD_NONE = 0x0000,
	KMOD_LSHIFT = 0x0001,
	KMOD_RSHIFT = 0x0002,
	KMOD_LCTRL = 0x0040,
	KMOD_RCTRL = 0x0080,
	KMOD_LALT = 0x0100,
	KMOD_RALT = 0x0200,
	KMOD_LMETA = 0x0400,
	KMOD_RMETA = 0x0800,
	KMOD_NUM = 0x1000,
	KMOD_CAPS = 0x2000,
	KMOD_MODE = 0x4000,
	KMOD_RESERVED = 0x8000
} SDLMod;

#define KMOD_CTRL  (KMOD_LCTRL | KMOD_RCTRL)
#define KMOD_SHIFT (KMOD_LSHIFT | KMOD_RSHIFT)
#define KMOD_ALT   (KMOD_LALT | KMOD_RALT)
#define KMOD_META  (KMOD_LMETA | KMOD_RMETA)

typedef struct SDL_keysym {
	Uint8 scancode;
	SDLKey sym;
	SDLMod mod;
	Uint16 unicode;
} SDL_keysym;

#define SDL_DEFAULT_REPEAT_DELAY    500
#define SDL_DEFAULT_REPEAT_INTERVAL 30

SDLMod SDL_GetModState(void);
void SDL_SetModState(SDLMod modstate);
int SDL_EnableUNICODE(int enable);
int SDL_EnableKeyRepeat(int delay, int interval);
Uint8 *SDL_GetKeyState(int *numkeys);

/* ---- Mouse ------------------------------------------------------------- */

#define SDL_BUTTON(X)       (1 << ((X) - 1))
#define SDL_BUTTON_LEFT      1
#define SDL_BUTTON_MIDDLE    2
#define SDL_BUTTON_RIGHT     3
#define SDL_BUTTON_WHEELUP   4
#define SDL_BUTTON_WHEELDOWN 5

Uint8 SDL_GetMouseState(int *x, int *y);
void SDL_WarpMouse(Uint16 x, Uint16 y);

/* ---- Joysticks ----------------------------------------------------------- */

typedef struct _SDL_Joystick SDL_Joystick;

#define SDL_HAT_CENTERED  0x00
#define SDL_HAT_UP        0x01
#define SDL_HAT_RIGHT     0x02
#define SDL_HAT_DOWN      0x04
#define SDL_HAT_LEFT      0x08
#define SDL_HAT_RIGHTUP   (SDL_HAT_RIGHT | SDL_HAT_UP)
#define SDL_HAT_RIGHTDOWN (SDL_HAT_RIGHT | SDL_HAT_DOWN)
#define SDL_HAT_LEFTUP    (SDL_HAT_LEFT | SDL_HAT_UP)
#define SDL_HAT_LEFTDOWN  (SDL_HAT_LEFT | SDL_HAT_DOWN)

int SDL_NumJoysticks(void);
const char *SDL_JoystickName(int index);
SDL_Joystick *SDL_JoystickOpen(int index);
void SDL_JoystickClose(SDL_Joystick *joystick);

/* ---- Events -------------------------------------------------------------- */

enum {
	SDL_NOEVENT = 0,
	SDL_ACTIVEEVENT,
	SDL_KEYDOWN,
	SDL_KEYUP,
	SDL_MOUSEMOTION,
	SDL_MOUSEBUTTONDOWN,
	SDL_MOUSEBUTTONUP,
	SDL_JOYAXISMOTION,
	SDL_JOYBALLMOTION,
	SDL_JOYHATMOTION,
	SDL_JOYBUTTONDOWN,
	SDL_JOYBUTTONUP,
	SDL_QUIT,
	SDL_SYSWMEVENT,
	SDL_EVENT_RESERVEDA,
	SDL_EVENT_RESERVEDB,
	SDL_VIDEORESIZE,
	SDL_VIDEOEXPOSE,
	SDL_USEREVENT = 24,
	SDL_NUMEVENTS = 32
};

#define SDL_EVENTMASK(X) (1 << (X))
#define SDL_ALLEVENTS 0xFFFFFFFF

typedef struct SDL_KeyboardEvent {
	Uint8 type, which, state;
	SDL_keysym keysym;
} SDL_KeyboardEvent;

typedef struct SDL_MouseMotionEvent {
	Uint8 type, which, state;
	Uint16 x, y;
	Sint16 xrel, yrel;
} SDL_MouseMotionEvent;

typedef struct SDL_MouseButtonEvent {
	Uint8 type, which, button, state;
	Uint16 x, y;
} SDL_MouseButtonEvent;

typedef struct SDL_JoyAxisEvent {
	Uint8 type, which, axis;
	Sint16 value;
} SDL_JoyAxisEvent;

typedef struct SDL_JoyHatEvent {
	Uint8 type, which, hat, value;
} SDL_JoyHatEvent;

typedef struct SDL_JoyButtonEvent {
	Uint8 type, which, button, state;
} SDL_JoyButtonEvent;

typedef struct SDL_ActiveEvent {
	Uint8 type, gain, state;
} SDL_ActiveEvent;

typedef struct SDL_ResizeEvent {
	Uint8 type;
	int w, h;
} SDL_ResizeEvent;

typedef union SDL_Event {
	Uint8 type;
	SDL_ActiveEvent active;
	SDL_KeyboardEvent key;
	SDL_MouseMotionEvent motion;
	SDL_MouseButtonEvent button;
	SDL_JoyAxisEvent jaxis;
	SDL_JoyHatEvent jhat;
	SDL_JoyButtonEvent jbutton;
	SDL_ResizeEvent resize;
} SDL_Event;

#define SDL_PRESSED  1
#define SDL_RELEASED 0

typedef enum { SDL_ADDEVENT, SDL_PEEKEVENT, SDL_GETEVENT } SDL_eventaction;

int SDL_PollEvent(SDL_Event *event);
int SDL_WaitEvent(SDL_Event *event);
int SDL_PushEvent(SDL_Event *event);
int SDL_PeepEvents(SDL_Event *events, int numevents, SDL_eventaction action, Uint32 mask);
void SDL_PumpEvents(void);
Uint8 SDL_EventState(Uint8 type, int state);

/* ---- Time -------------------------------------------------------------- */

Uint32 SDL_GetTicks(void);
void SDL_Delay(Uint32 ms);

/* ---- Sound -------------------------------------------------------------- */

#define AUDIO_U8     0x0008
#define AUDIO_S8     0x8008
#define AUDIO_U16LSB 0x0010
#define AUDIO_S16LSB 0x8010
#define AUDIO_U16    AUDIO_U16LSB
#define AUDIO_S16    AUDIO_S16LSB
#define AUDIO_U16SYS AUDIO_U16LSB
#define AUDIO_S16SYS AUDIO_S16LSB

typedef struct SDL_AudioSpec {
	int freq;
	Uint16 format;
	Uint8 channels;
	Uint8 silence;
	Uint16 samples;
	Uint16 padding;
	Uint32 size;
	void (*callback)(void *userdata, Uint8 *stream, int len);
	void *userdata;
} SDL_AudioSpec;

int SDL_OpenAudio(SDL_AudioSpec *desired, SDL_AudioSpec *obtained);
void SDL_PauseAudio(int pause_on);
void SDL_CloseAudio(void);
void SDL_LockAudio(void);
void SDL_UnlockAudio(void);

/* ---- Version ------------------------------------------------------------- */

#define SDL_MAJOR_VERSION 1
#define SDL_MINOR_VERSION 2
#define SDL_PATCHLEVEL    15

#ifdef __cplusplus
}
#endif

#endif /* BMTRS80_SDL_H_ */
