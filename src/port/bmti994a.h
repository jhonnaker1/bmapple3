/*
 * bmti994a.h - shared declarations for BMTI994A's front end to ti99sim.
 *
 * This file is part of BMTI994A, a bare metal TI-99/4A emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMTI994A_PORT_H_
#define BMTI994A_PORT_H_

#include <stddef.h>
#include <stdint.h>

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* USB HID usage codes (keyboard page) that BMTI994A itself uses. */
enum {
	USAGE_A = 0x04,
	USAGE_RETURN = 0x28, USAGE_ESCAPE = 0x29, USAGE_BACKSPACE = 0x2a,
	USAGE_TAB = 0x2b, USAGE_SPACE = 0x2c, USAGE_CAPS_LOCK = 0x39,
	USAGE_F1 = 0x3a, USAGE_F4 = 0x3d, USAGE_F10 = 0x43, USAGE_F11 = 0x44,
	USAGE_F12 = 0x45,
	USAGE_PAUSE = 0x48, USAGE_INSERT = 0x49, USAGE_HOME = 0x4a, USAGE_PAGEUP = 0x4b,
	USAGE_DELETE = 0x4c, USAGE_END = 0x4d, USAGE_PAGEDOWN = 0x4e,
	USAGE_RIGHT = 0x4f, USAGE_LEFT = 0x50, USAGE_DOWN = 0x51, USAGE_UP = 0x52,
	USAGE_KP_ENTER = 0x58, USAGE_POWER = 0x66,
	USAGE_LCTRL = 0xe0, USAGE_LSHIFT = 0xe1, USAGE_LALT = 0xe2, USAGE_LGUI = 0xe3,
	USAGE_RCTRL = 0xe4, USAGE_RSHIFT = 0xe5, USAGE_RALT = 0xe6, USAGE_RGUI = 0xe7
};

/* F12 opens the menu (as in BMCoco, BMApple2 and BMAtariST). The TI has
   no F keys of its own: F1 to F10 are its Fctn and a number (keymap.cpp). */
#define KEY_MENU   USAGE_F12

/* ---- platform.c --------------------------------------------------------- */

void bmti994a_main(void);
const char *bmti994a_sd_root(void);
/* PATH in the card's DIR folder ("" for the root). */
void bmti994a_card_path(char *path, unsigned size, const char *dir, const char *name);
/* The frame buffer shown on the display (RGB565), for the on-screen
   display. */
uint16_t *bmti994a_framebuffer(int *pitch_px);
/* Shows the on-screen display's 640x460 area (TRUE) or the emulator's
   picture (FALSE). */
void bmti994a_osd_view(int on);
/* Called while a menu waits: keeps sound fed and runs network requests. */
void bmti994a_idle(void);
double bmti994a_refresh_rate(void);
int bmti994a_vsync_locked(void);
void bmti994a_video_settings_changed(void);
/* The display's resolution setting changed (the Pi 5). */
void bmti994a_display_mode_changed(void);
/* Reboot or power off, closing files first. */
void bmti994a_request_power(int power_off);
/* Web UI requests waiting to be done; menus close for them. */
int bmti994a_pending_requests(void);
/* The machine emulated: "TI-99/4A (NTSC)". */
const char *bmti994a_machine_text(void);
/* How fast the emulation runs, in percent of the real machine's speed,
   over the last second or so. */
int bmti994a_speed_percent(void);
/* The disk activity line (disk_activity): on or off. */
int bmti994a_disk_activity(void);
void bmti994a_set_disk_activity(int on);

/* The TI's settings (in bmti994a.cfg) changed: the console, the TV
   standard or a peripheral. The TI is built again and starts afresh. */
void bmti994a_restart_machine(void);
/* Switches the TI off and on. */
void bmti994a_power_cycle(void);

/* usbsticks.c: the USB sticks as the folders USB:, USB2: and USB3: in the
   card's top folder. bmti994a_usb_path() writes the stick's own path for
   one in those folders ("/USB:/x.dsk" is "USB:/x.dsk") and returns the
   stick (0-2), or -1 for a path that isn't in them;
   bmti994a_usb_stick_of() is the stick a disk's path is on, or -1;
   bmti994a_usb_is_card_root() is whether a folder is the card's top one;
   bmti994a_usb_folder(i) the folder of the i-th stick plugged in, or NULL.
   bmti994a_check_usb_sticks(), once a second, takes out the disks on a
   stick pulled out. */
int bmti994a_usb_path(const char *path, char *out, size_t size);
int bmti994a_usb_stick_of(const char *path);
int bmti994a_usb_is_card_root(const char *path);
const char *bmti994a_usb_folder(int i);
void bmti994a_check_usb_sticks(void);
/* A cartridge (.ctg, or a cartridge's ROM file) in the slot, kept in
   bmti994a.cfg; NULL takes it out. Returns 0, or -1 if it can't be used. */
int bmti994a_set_cartridge(const char *path);
/* A disk image in DSK1-DSK3 (0-2), kept in bmti994a.cfg; NULL takes it
   out. Returns 0, or -1. */
int bmti994a_set_disk(int drive, const char *path);
/* Settings in bmti994a.cfg. */
int bmti994a_setting_on(const char *name, int default_value);
void bmti994a_save_setting(const char *name, const char *value);

/* ---- roms.c --------------------------------------------------------------- */

/* Makes ti99sim's files from the ROM dumps on the card (roms_make.cpp) and
   finds the consoles' ROMs. */
void bmti994a_roms_prepare(void);
/* The console ROM cartridges in the roms folder: paths and titles. */
int bmti994a_console_count(void);
const char *bmti994a_console_path(int n);
const char *bmti994a_console_name(int n);
/* The console to use: the console= setting's, else TI-994A.ctg, else the
   first found; NULL if there is none. */
const char *bmti994a_default_console(void);
int bmti994a_have_speech_rom(void);
int bmti994a_have_disk_rom(void);
/* The .ctg to load for PATH: PATH itself, or for a cartridge's ROM files
   the .ctg made from them in the cartridges folder. Returns 0, or -1. */
int bmti994a_cartridge_file(const char *path, char *ctg, unsigned size);

/* ---- audio.c ---------------------------------------------------------------- */

/* Opens the sound output; returns the rate in use (0 for none). */
unsigned bmti994a_sound_open(void);
unsigned bmti994a_sound_rate(void);
void bmti994a_feed_silence(void);
/* Plays the sound of the frame just run. */
void bmti994a_sound_frame(void);
/* The sound volume, 0-100 (kept in bmti994a.cfg). */
int bmti994a_volume(void);
void bmti994a_set_volume(int volume);

/* ---- screen.c ---------------------------------------------------------------- */

/* The frame buffer's size. */
#define BMTI994A_FB_W 640
#define BMTI994A_FB_H 480

/* Sets up the frame buffer: RGB565, BMTI994A_FB_W x BMTI994A_FB_H. */
void bmti994a_screen_init(uint16_t *pixels, int pitch_px);
/* Copies the TI's last picture to the frame buffer, if it changed (or
   FORCE). Returns TRUE if it was copied. */
int bmti994a_screen_copy(int force);
/* The picture's size, and the display's aspect ratio for it. */
void bmti994a_screen_view(int *w, int *h, double *aspect);
/* Lines at the bottom of the picture the notification and disk light are
   drawn over: they are copied again each frame. */
void bmti994a_screen_dirty_bottom(void);
/* The colours (palette=): see screen.c. */
#define BMTI994A_PALETTES 4
int bmti994a_palette(void);
void bmti994a_set_palette(int palette);
const char *bmti994a_palette_name(int palette);

/* ---- keymap.cpp ---------------------------------------------------------------- */

/* A key (USB HID usage) pressed or released on the TI's keyboard. */
void bmti994a_key(int usage, int pressed);
/* Releases every key held on the TI's keyboard (before a menu opens). */
void bmti994a_release_keys(void);
/* The TI's Alpha Lock (Caps Lock toggles it). */
int bmti994a_alpha_lock(void);
void bmti994a_set_alpha_lock(int on);
/* The arrow keys move a TI joystick (input.c) instead of the cursor. */
void bmti994a_set_arrow_joystick(int on);
/* The arrow keys' and Right Ctrl's joystick state, for input.c. */
void bmti994a_arrow_joystick(int *x, int *y, int *fire);

/* ---- input.c --------------------------------------------------------- */

/* Reads the keyboard, gamepads and GPIO joysticks into the TI, once a
   frame. Returns TRUE if the menu should open. */
int bmti994a_read_input(void);
/* Where each TI joystick (0 or 1) comes from. */
enum {
	JOY_NONE, JOY_PAD1, JOY_PAD2, JOY_GPIO1, JOY_GPIO2, JOY_KEYS, JOY_SOURCES
};
int bmti994a_joystick_source(int n);
void bmti994a_set_joystick_source(int n, int source);
const char *bmti994a_joystick_source_name(int source);

/* ---- statusbar.c --------------------------------------------------------- */

/* Draws the disk activity line (while the TI uses a disk) over the
   picture. */
void bmti994a_draw_disk_activity(uint16_t *fb, int pitch_px, int w, int h);

/* ---- menu.c ---------------------------------------------------------------- */

void bmti994a_menu(void);

#ifdef __cplusplus
}
#endif

#endif /* BMTI994A_PORT_H_ */
