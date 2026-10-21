/*
 * ti_machine.h - the emulated TI-99/4A (machine.cpp), for the C parts of
 * BMTI994A's front end.
 *
 * This file is part of BMTI994A, a bare metal TI-99/4A emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMTI994A_TI_MACHINE_H_
#define BMTI994A_TI_MACHINE_H_

#include <stdint.h>

#include "vdp_render.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TI_DRIVES 3

struct ti_settings {
	const char *console;    /* the console's .ctg (its ROM and GROMs) */
	int pal;                /* a European TI: 50 Hz, not 59.94 */
	int speech;             /* the Speech Synthesizer (if spchrom.bin is there) */
	int disk;               /* the Disk Controller (if ti-disk.ctg is there) */
	unsigned sound_rate;    /* the sound's rate, 0 for none */
};

/* Builds the TI (the console, the peripherals, the cartridge and disks it
   had) and switches it on. Returns 0, or -1 if the console's ROM can't be
   used. Starting again replaces the TI there was. */
int ti_start(const struct ti_settings *settings);
/* Switches it off: disks the TI changed are written back. */
void ti_stop(void);
int ti_running(void);

/* Runs the TI until its next vertical retrace: a frame. */
void ti_run_frame(void);
/* Frames a second: 59.94 (an American TI, NTSC) or 50 (PAL). */
double ti_frame_rate(void);
/* The last frame's picture: VDP_W x VDP_H TMS9918A colours (0-15). */
const uint8_t *ti_picture(void);
/* The backdrop colour (the border), and TRUE in 40 column text mode. */
int ti_backdrop(void);
/* Frames run since ti_start(). */
unsigned ti_frames(void);
/* Draw at most four sprites on a line, as the TMS9918A does. */
void ti_set_sprite_limit(int on);

/* The sound made since last asked (mono, at the rate ti_start() was
   given), at most MAX samples. */
unsigned ti_sound_read(int16_t *samples, unsigned max);
int ti_has_speech(void);

/* As switching the TI off and on (the cartridge and disks stay). */
void ti_reset(void);

/* A cartridge (.ctg) in the slot; the TI starts again. Returns 0, or -1
   if it can't be read. */
int ti_cartridge_insert(const char *path);
void ti_cartridge_remove(void);
/* The cartridge's title and file ("" if there is none). */
const char *ti_cartridge_title(void);
const char *ti_cartridge_path(void);
const char *ti_console_title(void);

/* The disk drives (DSK1-DSK3), with the Disk Controller. */
int ti_has_disk_controller(void);
/* Returns 0, or -1 if the image can't be read. */
int ti_disk_insert(int drive, const char *path);
void ti_disk_eject(int drive);
const char *ti_disk_path(int drive);
/* The disk controller's ROM is switched in: the TI is using the disks. */
int ti_disk_active(void);
/* Writes disks the TI changed back to the card. */
void ti_disk_flush(void);

/* Saved states (ti99sim's memory image files). Return 0 on success. */
int ti_save_state(const char *path);
int ti_load_state(const char *path);

/* The keyboard and joysticks (ti99sim's TMS9901): keys are its virtual
   keys (VK_*, itms9901.hpp), each pressed for a source key SYM (a USB HID
   usage) and released with it. */
void ti_keys_down(int sym, int vk1, int vk2);
void ti_key_up(int sym);
/* While TRUE, the TI doesn't see its Shift key held. */
void ti_hide_shift(int hide);
int ti_key_state(int vk);
/* Joystick N (0 or 1): X -1 left, 1 right; Y -1 down, 1 up. */
void ti_joystick(int n, int x, int y, int fire);

#ifdef __cplusplus
}
#endif

#endif /* BMTI994A_TI_MACHINE_H_ */
