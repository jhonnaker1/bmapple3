/*
 * platform.c - ti99sim's platform layer for BMTI994A.
 *
 * Does what ti99sim's SDL front end (src/sdl/main.cpp and ti994a-sdl.cpp)
 * does, on top of the Circle kernel services in src/host.h: builds the TI
 * from the ROMs on the card, runs it a frame (one TMS9918A retrace) at a
 * time, copies its picture to the display, plays its sound, and keeps its
 * disk images written back to the SD card. The TI itself is machine.cpp;
 * the keyboard is keymap.cpp, the joysticks input.c, the sound audio.c, the
 * picture screen.c, the menu menu.c and osd.c.
 *
 * Frames: when the display refreshes at (close to) the TI's rate (59.94 Hz
 * for an American TI, 50 Hz for a European one), each frame is shown on
 * its own display refresh, so scrolling is perfectly smooth; otherwise a
 * timer keeps the pace. On the Pi 4 and 5 the display is set to the TI's
 * rate.
 *
 * Settings: the TI's (console, TV standard, peripherals, cartridge, disks,
 * joysticks) and BMTI994A's (video, sound volume, network) are kept in
 * bmti994a.cfg in the card's root.
 *
 * This file is part of BMTI994A, a bare metal TI-99/4A emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../host.h"
#include "bmti994a.h"
#include "osd.h"
#include "ti_machine.h"

/* ---- Settings ---------------------------------------------------------------- */

const char *bmti994a_sd_root(void)
{
	return host_option("root", "/");
}

void bmti994a_card_path(char *path, unsigned size, const char *dir, const char *name)
{
	const char *root = bmti994a_sd_root();
	size_t len = strlen(root);
	snprintf(path, size, "%s%s%s%s%s", root, len > 0 && root[len - 1] == '/' ? "" : "/",
	         dir, dir[0] ? "/" : "", name);
}

int bmti994a_setting_on(const char *name, int default_value)
{
	const char *value = host_option(name, NULL);
	if (value == NULL || *value == '\0')
		return default_value;
	return strcmp(value, "1") == 0 || strcmp(value, "on") == 0
	    || strcmp(value, "yes") == 0 || strcmp(value, "true") == 0;
}

void bmti994a_save_setting(const char *name, const char *value)
{
	if (!host_option_set(name, value) || !host_options_save())
		printf("BMTI994A: cannot save %s= in bmti994a.cfg\n", name);
}

/* ---- Video ------------------------------------------------------------------- */

static uint16_t *fb_pixels;
static int fb_pitch_px;
static int osd_view;

static double refresh_rate = 60.0;
static int vsync_lock;
static double machine_rate;     /* the TI's frame rate the mode was set for */

uint16_t *bmti994a_framebuffer(int *pitch_px)
{
	*pitch_px = fb_pitch_px;
	return fb_pixels;
}

static void apply_view(void)
{
	int w, h;
	double aspect;
	if (osd_view) {
		host_video_set_view(0, 0, 640, 460, 640.0 / 460.0);
		return;
	}
	bmti994a_screen_view(&w, &h, &aspect);
	host_video_set_view(0, 0, w, h, aspect * host_option_double("aspect", 1.0));
}

void bmti994a_osd_view(int on)
{
	osd_view = on;
	apply_view();
	if (!on)
		bmti994a_screen_copy(TRUE);
}

static void clear_framebuffer(void)
{
	int y;
	for (y = 0; y < BMTI994A_FB_H; y++)
		memset(fb_pixels + y * fb_pitch_px, 0, BMTI994A_FB_W * 2);
}

static double ti_rate(void)
{
	return ti_running() ? ti_frame_rate() : (bmti994a_setting_on("pal", FALSE) ? 50.0 : 59.94);
}

static void measure_refresh_rate(void)
{
	enum { SKIP = 3, COUNT = 20 };
	double start = 0.0, rate;
	int i;
	for (i = 0; i < SKIP + COUNT; i++) {
		host_video_present(TRUE);
		if (i == SKIP - 1)
			start = host_time();
	}
	rate = COUNT / (host_time() - start);
	if (rate > 20.0 && rate < 250.0)
		refresh_rate = rate;
	printf("BMTI994A: display refresh rate %.3f Hz\n", refresh_rate);
}

static void update_sync_mode(void)
{
	const char *mode = host_option("vsync", "auto");
	double rate = ti_rate();
	if (strcmp(mode, "off") == 0 || strcmp(mode, "0") == 0)
		vsync_lock = FALSE;
	else if (strcmp(mode, "on") == 0 || strcmp(mode, "1") == 0)
		vsync_lock = TRUE;
	else {
		double ratio = refresh_rate / rate;
		vsync_lock = ratio > 0.98 && ratio < 1.02;
	}
	printf("BMTI994A: display %.2f Hz, TI %.2f Hz, %s\n", refresh_rate, rate,
	       vsync_lock ? "synchronised to the display" : "timer paced");
}

/* Where the host can set the video mode (the Pi 4 and 5), the display is
   set to the TI's rate, and timed again, whenever that changes. */
static void match_display_rate(void)
{
	double rate = ti_rate();
	if (rate == machine_rate)
		return;
	machine_rate = rate;
	if (host_display_match_rate(rate))
		measure_refresh_rate();
	update_sync_mode();
}

double bmti994a_refresh_rate(void)
{
	return refresh_rate;
}

int bmti994a_vsync_locked(void)
{
	return vsync_lock;
}

void bmti994a_video_settings_changed(void)
{
	if (fb_pixels == NULL)
		return;
	update_sync_mode();
	clear_framebuffer();
	apply_view();
	bmti994a_screen_copy(TRUE);
}

void bmti994a_display_mode_changed(void)
{
	machine_rate = 0.0;
	match_display_rate();
	bmti994a_sound_open();
	apply_view();
}

/* ---- Machine ------------------------------------------------------------- */

const char *bmti994a_machine_text(void)
{
	return ti_rate() == 50.0 ? "TI-99/4A (PAL)" : "TI-99/4A (NTSC)";
}

static char error_text[160];

/* The TI, as bmti994a.cfg has it: the console, the TV standard, the
   peripherals whose ROMs are there, the cartridge and the disks. */
static int start_machine(void)
{
	struct ti_settings s;
	const char *console = bmti994a_default_console();
	const char *cart;
	int d;
	if (console == NULL) {
		snprintf(error_text, sizeof error_text,
		         "There is no TI-99/4A console ROM in the roms folder (see roms/README.txt)");
		return -1;
	}
	for (d = 0; d < TI_DRIVES; d++) {
		char name[16];
		const char *path;
		snprintf(name, sizeof name, "dsk%d", d + 1);
		path = host_option(name, "");
		if (path[0] != '\0' && ti_disk_insert(d, path) != 0)
			printf("BMTI994A: %s=%s isn't there\n", name, path);
	}
	cart = host_option("cartridge", "");
	s.console = console;
	s.pal = bmti994a_setting_on("pal", FALSE);
	s.speech = bmti994a_setting_on("speech", TRUE) && bmti994a_have_speech_rom();
	s.disk = bmti994a_setting_on("disk_controller", TRUE) && bmti994a_have_disk_rom();
	s.sound_rate = bmti994a_setting_on("sound", TRUE) ? bmti994a_sound_rate() : 0;
	if (ti_start(&s) != 0) {
		snprintf(error_text, sizeof error_text, "The console ROM %s can't be used", console);
		return -1;
	}
	ti_set_sprite_limit(bmti994a_setting_on("sprite_limit", TRUE));
	if (cart[0] != '\0' && ti_cartridge_path()[0] == '\0') {
		char ctg[512];
		if (bmti994a_cartridge_file(cart, ctg, sizeof ctg) == 0 && ti_cartridge_insert(ctg) == 0)
			ti_reset();
		else
			printf("BMTI994A: cartridge=%s can't be used\n", cart);
	}
	bmti994a_set_alpha_lock(bmti994a_alpha_lock());
	machine_rate = 0.0;
	match_display_rate();
	return 0;
}

void bmti994a_restart_machine(void)
{
	bmti994a_release_keys();
	/* ROMs may have been copied to the card since. */
	bmti994a_roms_prepare();
	if (start_machine() != 0)
		osd_message(error_text, TRUE);
}

void bmti994a_power_cycle(void)
{
	bmti994a_release_keys();
	ti_reset();
}

int bmti994a_set_cartridge(const char *path)
{
	char ctg[512];
	if (path == NULL) {
		ti_cartridge_remove();
		ti_reset();
		bmti994a_save_setting("cartridge", "");
		return 0;
	}
	if (bmti994a_cartridge_file(path, ctg, sizeof ctg) != 0 || ti_cartridge_insert(ctg) != 0)
		return -1;
	ti_reset();
	bmti994a_save_setting("cartridge", ctg);
	return 0;
}

int bmti994a_set_disk(int drive, const char *path)
{
	char name[16];
	snprintf(name, sizeof name, "dsk%d", drive + 1);
	if (path == NULL) {
		ti_disk_eject(drive);
		bmti994a_save_setting(name, "");
		return 0;
	}
	if (ti_disk_insert(drive, path) != 0)
		return -1;
	bmti994a_save_setting(name, path);
	return 0;
}

/* ---- Speed --------------------------------------------------------------- */

static int speed_percent = 100;

int bmti994a_speed_percent(void)
{
	return speed_percent;
}

/* ---- Disk activity -------------------------------------------------------- */

static int da_enabled = -1;

int bmti994a_disk_activity(void)
{
	if (da_enabled < 0)
		da_enabled = host_option_int("disk_activity", 1) != 0;
	return da_enabled;
}

void bmti994a_set_disk_activity(int on)
{
	da_enabled = on != 0;
}

/* ---- Files ---------------------------------------------------------------- */

/* ti99sim keeps the disks in memory and writes them back when they're
   taken out. The Pi can be switched off at any time, so a disk the TI has
   used is written back once the disk controller has been left alone for
   two seconds, and everything is pushed out to the card once a second. */
static double disk_used_at;

static void write_back_disks(double now)
{
	if (ti_disk_active()) {
		disk_used_at = now;
		return;
	}
	if (disk_used_at != 0.0 && now - disk_used_at >= 2.0) {
		disk_used_at = 0.0;
		ti_disk_flush();
	}
}

static void sync_files(void)
{
	int fd;
	fflush(NULL);
	for (fd = 3; fd < 30; fd++)
		fsync(fd);
}

/* ---- Starting a file ------------------------------------------------------ */

static int has_ext(const char *path, const char *ext)
{
	const char *dot = strrchr(path, '.');
	return dot != NULL && strcasecmp(dot, ext) == 0;
}

/* The web UI's "start this file": a cartridge goes in the slot and the TI
   starts again with it; a disk image goes in DSK1. */
static void autostart(const char *path)
{
	static char usb_path[620];
	/* A file on a USB stick comes as the stick's own path ("USB:/x.dsk");
	   it goes in as the card's folder for the stick ("/USB:/x.dsk",
	   fswrap.c), as the menu has it, so bmti994a.cfg names it the same way. */
	if (path[0] != '/' && strncasecmp(path, "USB", 3) == 0 && strchr(path, ':') != NULL) {
		snprintf(usb_path, sizeof usb_path, "/%s", path);
		path = usb_path;
	}
	printf("Web UI: starting %s\n", path);
	if (has_ext(path, ".ctg") || has_ext(path, ".bin")) {
		if (bmti994a_set_cartridge(path) != 0)
			osd_notify("That isn't a cartridge");
		return;
	}
	if (has_ext(path, ".dsk") || has_ext(path, ".pc99") || has_ext(path, ".hfe")) {
		if (!ti_has_disk_controller())
			osd_notify("There is no Disk Controller (see roms/README.txt)");
		else if (bmti994a_set_disk(0, path) != 0)
			osd_notify("Cannot open that disk image");
		else
			osd_notify("The disk is in DSK1");
		return;
	}
	printf("Web UI: %s is not a cartridge or a disk image\n", path);
	osd_notify("Only cartridges and disk images can be started");
}

/* ---- Requests from the web UI ------------------------------------------ */

static volatile int request_power = -1;   /* 0 reboot, 1 power off */
static volatile int request_coldstart = FALSE;
static char autostart_path[600];
static volatile int request_autostart = FALSE;

void bmti994a_request_power(int power_off)
{
	request_power = power_off ? 1 : 0;
}

/* Called by the web UI. */
void bmti994a_request_coldstart(void)
{
	request_coldstart = TRUE;
}

/* Called by the web UI ("start this file"), on core 0: the emulator takes
   it up between frames (handle_requests()). One at a time. */
void emu_autostart_interrupt(const char *path)
{
	if (request_autostart)
		return;
	snprintf(autostart_path, sizeof autostart_path, "%s", path);
	__sync_synchronize();
	request_autostart = TRUE;
}

int bmti994a_pending_requests(void)
{
	return request_power >= 0 || request_coldstart || request_autostart;
}

static void power(int off)
{
	printf("%s\n", off ? "Shutting down" : "Rebooting");
	/* Disks the TI changed are written back. */
	ti_stop();
	sync_files();
	if (off)
		host_power_off();
	else
		host_reboot();
}

static void handle_requests(void)
{
	if (request_autostart) {
		__sync_synchronize();
		autostart(autostart_path);
		request_autostart = FALSE;
	}
	if (request_coldstart) {
		request_coldstart = FALSE;
		printf("Web UI: restart\n");
		bmti994a_power_cycle();
	}
	if (request_power >= 0) {
		int off = request_power;
		request_power = -1;
		power(off);
	}
}

static double last_sync_time;

void bmti994a_idle(void)
{
	double now = host_time();
	bmti994a_feed_silence();
	if (now - last_sync_time >= 1.0) {
		last_sync_time = now;
		write_back_disks(now);
		sync_files();
		bmti994a_check_usb_sticks();
	}
	if (request_power >= 0)
		handle_requests();
}

/* ---- Starting ----------------------------------------------------------- */

static void show_network_address(void)
{
	static int shown;
	char address[32];
	if (shown || !bmti994a_setting_on("webui", TRUE))
		return;
	if (host_network_address(address, sizeof(address))) {
		char text[64];
		snprintf(text, sizeof(text), "Web UI: http://%s/", address);
		osd_notify(text);
		shown = TRUE;
	}
}

/* The TI can't start: says why. The menu (F12) still works, and the web
   UI, to copy the ROMs to the card. */
static void stopped(const char *why)
{
	char text[320];
	snprintf(text, sizeof text, "%s.\n\nCopy the ROM files to the card (with the web UI, or "
	         "in a computer), then reboot. F12 opens the menu.", why);
	printf("BMTI994A: %s\n", why);
	for (;;) {
		osd_open();
		osd_message(text, FALSE);
		while (!bmti994a_read_input()) {
			bmti994a_idle();
			handle_requests();
			host_video_present(TRUE);
		}
		osd_close();
		bmti994a_menu();
		if (ti_running())
			return;
	}
}

void bmti994a_main(void)
{
	int pitch;
	double last_second, frame_due = 0.0;
	unsigned frames_at_second;

	if (host_video_init(BMTI994A_FB_W, BMTI994A_FB_H, &fb_pixels, &pitch) != 0) {
		printf("BMTI994A: no display\n");
		for (;;)
			host_sleep_us(1000000);
	}
	fb_pitch_px = pitch / 2;
	clear_framebuffer();
	bmti994a_screen_init(fb_pixels, fb_pitch_px);
	apply_view();
	host_display_match_rate(ti_rate());
	measure_refresh_rate();

	bmti994a_sound_open();
	bmti994a_roms_prepare();
	if (start_machine() != 0)
		stopped(error_text);
	apply_view();

	last_second = host_time();
	frames_at_second = ti_frames();
	for (;;) {
		double now;

		if (bmti994a_read_input()) {
			bmti994a_release_keys();
			bmti994a_menu();
			apply_view();
			bmti994a_screen_copy(TRUE);
			frame_due = 0.0;
			last_second = host_time();
			frames_at_second = ti_frames();
		}

		/* A frame: the TI runs until its next vertical retrace. */
		ti_run_frame();
		bmti994a_sound_frame();

		if (!osd_view) {
			int w, h;
			double aspect;
			bmti994a_screen_copy(FALSE);
			bmti994a_screen_view(&w, &h, &aspect);
			bmti994a_draw_disk_activity(fb_pixels, fb_pitch_px, w, h);
			if (osd_draw_notification(fb_pixels, fb_pitch_px, w, h))
				bmti994a_screen_dirty_bottom();
		}
		host_video_present(vsync_lock);
		if (!vsync_lock) {
			/* Paced by the clock instead. */
			double period = 1.0 / ti_rate();
			now = host_time();
			if (frame_due == 0.0 || now - frame_due > 0.25)
				frame_due = now;
			frame_due += period;
			if (frame_due > now)
				host_sleep_us((unsigned) ((frame_due - now) * 1000000.0));
		}

		now = host_time();
		write_back_disks(now);
		if (now - last_second >= 1.0) {
			speed_percent = (int) ((ti_frames() - frames_at_second) / (now - last_second)
			                       / ti_rate() * 100.0 + 0.5);
			last_second = now;
			frames_at_second = ti_frames();
			match_display_rate();
			sync_files();
			bmti994a_check_usb_sticks();
			show_network_address();
		}
		handle_requests();
	}
}
