/*
 * bmapple3.h - shared declarations for BMApple3's front end to its Apple
 * III core (src/apple3/a3core.h).
 *
 * This file is part of BMApple3, a bare metal Apple III emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMAPPLE3_PORT_H_
#define BMAPPLE3_PORT_H_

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

/* USB HID usage codes (keyboard page) that BMApple3 itself uses. */
enum {
	USAGE_A = 0x04,
	USAGE_RETURN = 0x28, USAGE_ESCAPE = 0x29, USAGE_BACKSPACE = 0x2a,
	USAGE_TAB = 0x2b, USAGE_SPACE = 0x2c, USAGE_CAPS_LOCK = 0x39,
	USAGE_F1 = 0x3a, USAGE_F4 = 0x3d, USAGE_F7 = 0x40, USAGE_F8 = 0x41,
	USAGE_F9 = 0x42, USAGE_F10 = 0x43, USAGE_F11 = 0x44, USAGE_F12 = 0x45,
	USAGE_PAUSE = 0x48, USAGE_INSERT = 0x49, USAGE_HOME = 0x4a, USAGE_PAGEUP = 0x4b,
	USAGE_DELETE = 0x4c, USAGE_END = 0x4d, USAGE_PAGEDOWN = 0x4e,
	USAGE_RIGHT = 0x4f, USAGE_LEFT = 0x50, USAGE_DOWN = 0x51, USAGE_UP = 0x52,
	USAGE_KP_ENTER = 0x58, USAGE_POWER = 0x66,
	USAGE_LCTRL = 0xe0, USAGE_LSHIFT = 0xe1, USAGE_LALT = 0xe2, USAGE_LGUI = 0xe3,
	USAGE_RCTRL = 0xe4, USAGE_RSHIFT = 0xe5, USAGE_RALT = 0xe6, USAGE_RGUI = 0xe7
};

/* F12 opens the menu (as in the other BM emulators); F11 is the Apple
   III's RESET key (Ctrl-F11 CTRL-RESET). */
#define KEY_MENU   USAGE_F12
#define KEY_RESET  USAGE_F11

/* ---- platform.c --------------------------------------------------------- */

void bmapple3_main(void);
const char *bmapple3_sd_root(void);
/* PATH in the card's DIR folder ("" for the root). */
void bmapple3_card_path(char *path, unsigned size, const char *dir, const char *name);
/* The frame buffer shown on the display (RGB565), for the on-screen
   display. */
uint16_t *bmapple3_framebuffer(int *pitch_px);
/* Shows the on-screen display's 640x460 area (TRUE) or the emulator's
   picture (FALSE). */
void bmapple3_osd_view(int on);
/* The updater's 640x480 screen (src/update/update_host.c), before the Apple
   III starts: only its own keys, and a reboot from the web UI. */
void bmapple3_updating(int on);
/* Called while a menu waits: keeps sound fed and runs network requests. */
void bmapple3_idle(void);
double bmapple3_refresh_rate(void);
int bmapple3_vsync_locked(void);
void bmapple3_video_settings_changed(void);
/* The display's resolution setting changed (the Pi 5). */
void bmapple3_display_mode_changed(void);
/* Reboot or power off, closing files first. */
void bmapple3_request_power(int power_off);
void bmapple3_request_coldstart(void);
/* Web UI requests waiting to be done; menus close for them. */
int bmapple3_pending_requests(void);
/* The machine emulated: "Apple III, 256K". */
const char *bmapple3_machine_text(void);
/* How fast the emulation runs, in percent of the real machine's speed,
   over the last second or so. */
int bmapple3_speed_percent(void);
/* The disk activity line (disk_activity): on or off. */
int bmapple3_disk_activity(void);
void bmapple3_set_disk_activity(int on);
/* Settings: the running profile's or bmapple3.cfg's (profiles.h). */
int bmapple3_setting_on(const char *name, int default_value);
void bmapple3_save_setting(const char *name, const char *value);

/* The Apple III's memory: 128, 256 or 512 (K); a change switches it off
   and on. */
int bmapple3_ram(void);
void bmapple3_set_ram(int kb);
/* Resets the Apple III: CTRL-RESET, or switching it off and on. */
void bmapple3_reset(int power_on);
/* The floppy drives: the built-in one (.d1) and three external ones (.d2
   to .d4). A disk image in drive N (0-3), or NULL to take it out. Returns
   0, or -1. */
#define BMAPPLE3_DRIVES 4
int bmapple3_set_disk(int drive, const char *path);
/* The disk in drive N, or "". */
const char *bmapple3_disk(int drive);
/* Whether the boot ROM is there: without it nothing goes in a drive. */
int bmapple3_have_rom(void);
/* The slots: 1-4, each with a card (BMAPPLE3_CARDS kinds: 0 none, 1 the
   CFFA 2.0 CompactFlash card, 2 the ThunderClock Plus, 3 PCPI's Applicard,
   4 the Focus Drive, 5 the Titan /// Plus II, 6 the SoftCard ///, 7 the
   Mockingboard, 8 the Mouse Card, 9 the CMS SCSI II card, 10 the
   Grafex-32) by slot1= to slot4=; a change switches the Apple III off and
   on. */
#define BMAPPLE3_CARDS 11
int bmapple3_slot_card(int slot);
void bmapple3_set_slot_card(int slot, int card);
const char *bmapple3_card_title(int card);
/* The card called NAME in the settings ("cffa2"); 0 for none. */
int bmapple3_card_named(const char *name);
int bmapple3_cffa_slot(void);              /* the hard-disk card's; 0: none */
const char *bmapple3_card_problem(void);   /* "" or why a card is missing */
/* The hard-disk card's two hard disks (hd1=, hd2=). Setting one puts
   the CFFA card in slot 1 if it has none, and starts afresh. */
#define BMAPPLE3_HARD_DISKS 2
const char *bmapple3_hard_disk(int unit);
int bmapple3_set_hard_disk(int unit, const char *path);
/* Saved states: ten slots (0-9), states/state0.a3s to state9.a3s. Loading
   one puts in the memory and cards it was saved with. Returns 0, -1
   (nothing changed) or -2 (a damaged state: the Apple III starts afresh). */
int bmapple3_state_exists(int n);
int bmapple3_save_state(int n);
int bmapple3_load_state(int n);
int bmapple3_load_state_file(const char *path);
/* Write protection for the disks put in from now on (write_protect=). */
int bmapple3_write_protect(void);
void bmapple3_set_write_protect(int on);
/* As fast as the Pi can run it. */
int bmapple3_turbo(void);
void bmapple3_set_turbo(int on);
/* The Apple III's screen as text, a line each row (the PC simulator's
   tests). */
void bmapple3_screen_text(char *out, size_t size);

/* usbsticks.c: the USB sticks as the folders USB:, USB2: and USB3: in the
   card's top folder. bmapple3_usb_path() writes the stick's own path for
   one in those folders ("/USB:/x.dsk" is "USB:/x.dsk") and returns the
   stick (0-2), or -1 for a path that isn't in them;
   bmapple3_usb_stick_of() is the stick a disk's path is on, or -1;
   bmapple3_usb_is_card_root() is whether a folder is the card's top one;
   bmapple3_usb_folder(i) the folder of the i-th stick plugged in, or NULL.
   bmapple3_check_usb_sticks(), once a second, takes out the disks on a
   stick pulled out. */
int bmapple3_usb_path(const char *path, char *out, size_t size);
int bmapple3_usb_stick_of(const char *path);
/* A path as the web UI has it ("SD:/disks/x.dsk", "USB:/x.dsk") as the menu
   has it ("/disks/x.dsk", "/USB:/x.dsk"); BUF holds it when it is changed. */
const char *bmapple3_menu_path(const char *path, char *buf, size_t size);
int bmapple3_usb_is_card_root(const char *path);
const char *bmapple3_usb_folder(int i);
void bmapple3_check_usb_sticks(void);

/* ---- serial.c ----------------------------------------------------------- */

/* The serial port (serial=): "none", "printer" (printer/serial.txt) or
   "tcp:HOST:PORT". */
const char *bmapple3_serial_setting(void);
void bmapple3_set_serial(const char *setting);
void bmapple3_serial_frame(void);
void bmapple3_serial_flush(void);

/* ---- roms.c --------------------------------------------------------------- */

/* The boot ROM's file name in the roms folder (rom=, apple3.rom). */
const char *bmapple3_rom_name(void);
/* Saves rom=NAME and switches the Apple III off and on with that ROM; -1
   (and nothing changed) if roms/NAME isn't a 4K ROM. */
int bmapple3_set_boot_rom(const char *name);
/* Reads it. Returns 0, or -1 if it isn't there. */
int bmapple3_load_rom(uint8_t rom[4096]);

/* ---- audio.c ---------------------------------------------------------------- */

/* Opens the sound output; returns the rate in use (0 for none). */
unsigned bmapple3_sound_open(void);
unsigned bmapple3_sound_rate(void);
void bmapple3_feed_silence(void);
/* Plays the sound the Apple III made in the last frame. */
void bmapple3_sound_frame(void);
/* The sound volume, 0-100 (kept in bmapple3.cfg). */
int bmapple3_volume(void);
void bmapple3_set_volume(int volume);

/* ---- screen.c ---------------------------------------------------------------- */

/* The frame buffer's size: the Apple III's 560x384 (each line twice), and
   the menu's 640x460. */
#define BMAPPLE3_FB_W 800
#define BMAPPLE3_FB_H 600

void bmapple3_screen_init(uint16_t *pixels, int pitch_px);
/* Copies the Apple III's picture to the frame buffer. */
int bmapple3_screen_copy(int force);
/* The picture's size, and the display's aspect ratio for it. */
void bmapple3_screen_view(int *w, int *h, double *aspect);
void bmapple3_screen_dirty_bottom(void);
/* F10: the Grafex-32 card's screen in place of the Apple III's, or back
   (nothing without the card). */
void bmapple3_toggle_grafex(void);
/* The monitor (palette=): see screen.c. */
#define BMAPPLE3_PALETTES 4
int bmapple3_palette(void);
void bmapple3_set_palette(int palette);
const char *bmapple3_palette_name(int palette);

/* ---- input.c --------------------------------------------------------- */

/* Reads the keyboard, gamepads and GPIO joysticks into the Apple III.
   Returns TRUE if the menu should open. */
int bmapple3_read_input(void);
/* Releases every key held (before a menu opens). */
void bmapple3_release_keys(void);
/* ALPHA LOCK (Caps Lock). */
int bmapple3_alpha_lock(void);
void bmapple3_set_alpha_lock(int on);
/* Where the Apple III's joystick comes from. */
enum {
	JOY_NONE, JOY_PAD1, JOY_PAD2, JOY_GPIO1, JOY_GPIO2, JOY_SOURCES
};
int bmapple3_joystick_source(void);
void bmapple3_set_joystick_source(int source);
const char *bmapple3_joystick_source_name(int source);

/* ---- menu.c ---------------------------------------------------------------- */

void bmapple3_menu(void);

#ifdef __cplusplus
}
#endif

#endif /* BMAPPLE3_PORT_H_ */
