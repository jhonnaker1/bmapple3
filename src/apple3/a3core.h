/*
 * BMApple3 - Apple III emulator core, C interface for the front end.
 *
 * Copyright (C) 2026 jhonnaker1. GNU General Public License version 3 or later.
 */
#ifndef A3CORE_H
#define A3CORE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define A3_SCREEN_W 560
#define A3_SCREEN_H 192
#define A3_DRIVES 4

/* modifier keys (a3_set_modifiers) */
#define A3_MOD_CAPS        0x01
#define A3_MOD_LSHIFT      0x02
#define A3_MOD_RSHIFT      0x04
#define A3_MOD_CTRL        0x08
#define A3_MOD_OPEN_APPLE  0x10
#define A3_MOD_SOLID_APPLE 0x20

/* keys: the AY-3600 matrix position, x * 10 + y (see a3keys.h) */

/* rom: 4096 bytes (apple3.rom); ram_kb: 128, 256 or 512 */
int a3_init(const uint8_t *rom, int ram_kb);
/* Another 4K boot ROM, used from the next power-on. */
void a3_set_rom(const uint8_t *rom);
void a3_set_ram(int ram_kb);              /* takes effect at a3_power_on */
/* Hardware-documented CPU timing (Apple's timing PROM and video scan ROM)
   instead of MAME's; see shim/NClock.hpp */
void a3_set_documented_timing(int on);
int a3_ram_kb(void);
void a3_power_on(void);                   /* cold start */
void a3_reset_key(int with_ctrl);         /* RESET (NMI) or CTRL-RESET */

int a3_mount(int drive, const char *path, int read_only);
void a3_eject(int drive);
int a3_flush(int drive);                  /* write changes back to the image */
const char *a3_disk_name(int drive);      /* NULL if empty */
/* the image's path: a .dsk that couldn't hold what was written becomes
   the .woz saved beside it (a3_flush) */
const char *a3_disk_path(int drive);
int a3_disk_active(void);                 /* drive whose motor runs, or -1 */

/* slots 1-4: a card by name, with its ROM: "cffa2" (4K, cffa20ee02.bin),
   "thclock" (2K, "thunderclock plus rom.bin"), "applicard" (2K,
   applicard-v9.bin); "" / NULL for none.
   Returns 0, or -1. */
int a3_slot_set(int slot, const char *card, const uint8_t *rom, int rom_size);
const char *a3_slot_card(int slot);       /* NULL for an empty slot */
/* the Grafex-32 card's own screen: W x H dots, each 0 (black) or 1
   (white), drawn afresh by each call. Returns -1 if there is no Grafex
   card, 0 if its display is off (all black), 1 if on. */
int a3_grafex_screen(const uint8_t **dots, int *w, int *h);
/* the CFFA card's two drives (raw images of 512-byte sectors) */
#define A3_HARD_DISKS 2
int a3_hd_mount(int unit, const char *path, int read_only);
void a3_hd_eject(int unit);
const char *a3_hd_name(int unit);         /* the image's path, NULL if empty */
void a3_slots_flush(void);

/* the serial port (6551): bytes the Apple III sent, and bytes for it to
   receive (at the baud rate it set); room is how many more fit */
int a3_serial_take(uint8_t *buf, int max);
int a3_serial_give(const uint8_t *buf, int n);
int a3_serial_room(void);
/* HOOK runs when the Apple III polls the serial port and nothing has come
   in (NULL: none) */
void a3_serial_idle_hook(void (*hook)(void));

/* saved states: the whole machine, with the paths of the images in its
   drives and on the CFFA card (their changes are written to them first).
   A state is for the build that saved it. a3_state_info gives the memory
   (KB) and the cards in slots 1-4 a state was saved with (cards[slot],
   "" for none), which must be in place before it is loaded. Returns 0, or
   -1 (no state); a3_state_load also -2 (other cards in the slots: nothing
   changed) or -3 (damaged: the Apple III is switched on afresh). */
int a3_state_save(const char *path);
int a3_state_info(const char *path, int *ram_kb, char cards[5][16]);
int a3_state_load(const char *path);

/* runs one video frame (262 lines, 1/59.94 s of Apple III time) */
void a3_run_frame(void);
uint64_t a3_cycles(void);
uint64_t a3_time_us(void);                /* emulated time */

/* 560x192, each byte a palette index 0..31 */
const uint8_t *a3_screen(void);
const uint32_t *a3_palette(void);         /* 32 entries, 0x00RRGGBB */
int a3_video_mode(void);                  /* 0 text40, 1 text80, 2 hgr, 3 chgr, 4 shgr, 5 chires,
                                             Apple II emulation: 6 lo-res, 7 lo-res + text, 8 hgr + text */
int a3_screen_text(char *out, int size);  /* the text screen as ASCII lines */

void a3_key(int matrix, int down);
void a3_set_modifiers(int mods);
void a3_joystick(int n, int x, int y, int buttons);   /* x, y 0..255 */
/* the mouse moves (for the Apple II Mouse Card); button 1 is down */
void a3_mouse(int dx, int dy, int button);

/* sound: 16-bit mono samples at the rate given to a3_audio_rate */
void a3_audio_rate(int hz);
int a3_audio_read(int16_t *buf, int max);

/* host hooks the front end may set */
extern void (*a3_get_time)(int *year, int *mon, int *mday, int *wday,
                           int *hour, int *min, int *sec);

/* debugging */
uint8_t a3_peek(uint32_t ram_offset);
uint16_t a3_pc(void);
void a3_trace(int on);
void a3_debug_dump(void);

#ifdef __cplusplus
}
#endif

#endif
