/*
 * platform.c - BMApple3's main loop: the Apple III core on the Pi.
 *
 * Runs the Apple III (src/apple3, a3core.h) a frame at a time, 59.94 times
 * a second by the Pi's clock, on top of the Circle kernel services in
 * src/host.h: shows each frame's picture, plays its sound, reads the
 * keyboard and joysticks, opens the menu (F12) and does the web UI's
 * requests.
 *
 * Settings, in bmapple3.cfg in the card's root: the memory (ram=), the
 * disks in the drives (disk1= to disk4=), the boot ROM's file (rom=) and
 * the family's video, sound, network and joystick settings. The machine's
 * are the running profile's, if it isn't Main (profiles.c).
 *
 * This file is part of BMApple3, a bare metal Apple III emulator for the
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
#include "a3core.h"
#include "bmapple3.h"
#include "osd.h"
#include "profiles.h"
#include "screen_capture.h"
#include "webjob.h"
#include "../update/update.h"

/* ---- Settings ---------------------------------------------------------------- */

const char *bmapple3_sd_root(void)
{
	return host_option("root", "/");
}

void bmapple3_card_path(char *path, unsigned size, const char *dir, const char *name)
{
	const char *root = bmapple3_sd_root();
	size_t len = strlen(root);
	snprintf(path, size, "%s%s%s%s%s", root, len > 0 && root[len - 1] == '/' ? "" : "/",
	         dir, dir[0] ? "/" : "", name);
}

int bmapple3_setting_on(const char *name, int default_value)
{
	const char *value = bmapple3_option(name, NULL);
	if (value == NULL || *value == '\0')
		return default_value;
	return strcmp(value, "1") == 0 || strcmp(value, "on") == 0
	    || strcmp(value, "yes") == 0 || strcmp(value, "true") == 0;
}

void bmapple3_save_setting(const char *name, const char *value)
{
	if (!bmapple3_option_save(name, value))
		printf("BMApple3: cannot save %s= in bmapple3.cfg\n", name);
}

/* ---- Video ------------------------------------------------------------------- */

/* The Apple III's NTSC monitor: 262 lines of 910 dots of 14.318 MHz. */
#define A3_RATE (14318181.0 / (910.0 * 262.0))

static uint16_t *fb_pixels;
static int fb_pitch_px;
static int osd_view;
static int updating;            /* the updater's screen (src/update/) */

static double refresh_rate = 60.0;
static double machine_rate;     /* the rate the mode was set for */

uint16_t *bmapple3_framebuffer(int *pitch_px)
{
	*pitch_px = fb_pitch_px;
	return fb_pixels;
}

static void apply_view(void)
{
	int w, h;
	double aspect;
	if (updating) {
		host_video_set_view(0, 0, 640, 480, 640.0 / 480.0);
		return;
	}
	if (osd_view) {
		host_video_set_view(0, 0, 640, 460, 640.0 / 460.0);
		return;
	}
	bmapple3_screen_view(&w, &h, &aspect);
	host_video_set_view(0, 0, w, h, aspect * host_option_double("aspect", 1.0));
}

void bmapple3_osd_view(int on)
{
	osd_view = on;
	apply_view();
	if (!on)
		bmapple3_screen_copy(TRUE);
}

static void clear_framebuffer(void)
{
	int y;
	for (y = 0; y < BMAPPLE3_FB_H; y++)
		memset(fb_pixels + y * fb_pitch_px, 0, BMAPPLE3_FB_W * 2);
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
	printf("BMApple3: display refresh rate %.3f Hz\n", refresh_rate);
}

/* Where the host can set the video mode (the Pi 4 and 5), the display is
   set to the Apple III's 60 Hz. */
static void match_display_rate(void)
{
	if (machine_rate == 60.0)
		return;
	machine_rate = 60.0;
	if (host_display_match_rate(60.0))
		measure_refresh_rate();
}

double bmapple3_refresh_rate(void)
{
	return refresh_rate;
}

/* The Apple III keeps to the Pi's clock; each frame is shown as soon as it
   is drawn, not locked to the display. */
int bmapple3_vsync_locked(void)
{
	return FALSE;
}

void bmapple3_video_settings_changed(void)
{
	if (fb_pixels == NULL)
		return;
	clear_framebuffer();
	apply_view();
	bmapple3_screen_copy(TRUE);
}

void bmapple3_display_mode_changed(void)
{
	machine_rate = 0.0;
	match_display_rate();
	bmapple3_sound_open();
	apply_view();
}

/* ---- Machine ------------------------------------------------------------- */

static int have_rom;
static uint8_t rom[4096];

int bmapple3_have_rom(void)
{
	return have_rom;
}

static char disk_paths[BMAPPLE3_DRIVES][300];
static int pace_restart;   /* (below) */

int bmapple3_ram(void)
{
	int kb = bmapple3_option_int("ram", 256);
	return kb == 128 || kb == 512 ? kb : 256;
}

const char *bmapple3_machine_text(void)
{
	static char text[64];
	snprintf(text, sizeof text, "Apple III, %dK", a3_ram_kb());
	return text;
}

/* timing=documented: the CPU's speed as Apple's timing PROM sets it (only
   RAM waits for the video, the VIAs/ACIA/clock run at 1 MHz); timing=mame
   (the default): as MAME times it */
static int documented_timing(void)
{
	return strcmp(bmapple3_option("timing", "mame"), "documented") == 0;
}

static void power_on(void)
{
	if (!have_rom)
		return;
	a3_set_ram(bmapple3_ram());
	a3_set_documented_timing(documented_timing());
	a3_power_on();
}

void bmapple3_set_ram(int kb)
{
	char text[8];
	if (kb != 128 && kb != 256 && kb != 512)
		return;
	snprintf(text, sizeof text, "%d", kb);
	bmapple3_save_setting("ram", text);
	printf("BMApple3: %dK of memory\n", kb);
	bmapple3_release_keys();
	power_on();
}

int bmapple3_set_boot_rom(const char *name)
{
	uint8_t other[4096];
	char old[64];
	snprintf(old, sizeof old, "%s", bmapple3_rom_name());
	bmapple3_save_setting("rom", name);
	if (bmapple3_load_rom(other) != 0) {
		bmapple3_save_setting("rom", old);
		return -1;
	}
	memcpy(rom, other, sizeof rom);
	a3_set_rom(rom);
	have_rom = TRUE;
	bmapple3_release_keys();
	power_on();
	return 0;
}

void bmapple3_reset(int cold)
{
	bmapple3_release_keys();
	if (!have_rom)
		return;
	if (cold)
		power_on();
	else
		a3_reset_key(TRUE);
}

int bmapple3_write_protect(void)
{
	return bmapple3_setting_on("write_protect", FALSE);
}

void bmapple3_set_write_protect(int on)
{
	bmapple3_save_setting("write_protect", on ? "1" : "0");
}

const char *bmapple3_disk(int drive)
{
	if (drive < 0 || drive >= BMAPPLE3_DRIVES || a3_disk_name(drive) == NULL)
		return "";
	return disk_paths[drive];
}

static void save_disk_setting(int drive)
{
	char name[8];
	snprintf(name, sizeof name, "disk%d", drive + 1);
	bmapple3_save_setting(name, disk_paths[drive]);
}

int bmapple3_set_disk(int drive, const char *path)
{
	struct stat st;
	if (drive < 0 || drive >= BMAPPLE3_DRIVES)
		return -1;
	if (path == NULL) {
		a3_eject(drive);
		disk_paths[drive][0] = '\0';
		save_disk_setting(drive);
		return 0;
	}
	if (stat(path, &st) != 0 || S_ISDIR(st.st_mode))
		return -1;
	if (a3_mount(drive, path, bmapple3_write_protect()) != 0) {
		printf("BMApple3: cannot use %s\n", path);
		a3_eject(drive);
		/* the disk that was there goes back in */
		if (disk_paths[drive][0]
		    && a3_mount(drive, disk_paths[drive], bmapple3_write_protect()) != 0) {
			a3_eject(drive);
			disk_paths[drive][0] = '\0';
			save_disk_setting(drive);
		}
		return -1;
	}
	snprintf(disk_paths[drive], sizeof disk_paths[drive], "%s", path);
	printf("BMApple3: %s in drive .D%d\n", path, drive + 1);
	save_disk_setting(drive);
	return 0;
}

/* ---- Slots and hard disks -------------------------------------------------- */

/* The cards: the core's name, the menu's, each card's ROM in the roms
   folder (MAME's names, from the zips docs/ROMS.txt lists) and its size,
   and whether it is a hard-disk card (one at a time, for hd1= and hd2=). */
static const struct {
	const char *name, *title, *rom;
	int rom_size, hd;
	const char *rom2;   /* a second ROM, the same size, after the first */
} cards[BMAPPLE3_CARDS] = {
	{"", "(empty)", "", 0, 0, NULL},
	{"cffa2", "CFFA 2.0 CompactFlash", "cffa20ee02.bin", 4096, 1, NULL},
	{"thclock", "ThunderClock Plus", "thunderclock plus rom.bin", 2048, 0, NULL},
	{"applicard", "PCPI Applicard (CP/M)", "applicard-v9.bin", 2048, 0, NULL},
	{"focusdrive", "Focus Drive (IDE)", "focusrom.bin", 4096, 1, NULL},
	{"titan3plus2", "Titan /// Plus II", "", 0, 0, NULL},
	{"softcard3", "Microsoft SoftCard /// (CP/M)", "softcard3.rom", 256, 0, NULL},
	{"mockingboard", "Mockingboard (sound)", "", 0, 0, NULL},
	{"mouse", "Apple II Mouse Card", "341-0270-c.4b", 2048, 0, "341-0269.2b"},
	{"cmsscsi", "CMS SCSI II (hard disks)", "cms scsi ii interface card rom 3-1-90.bin", 8192, 1, NULL},
	{"grafex", "Grafex-32 (graphics, F10)", "", 0, 0, NULL},
};
#define card_names(c) cards[c].name
#define card_titles(c) cards[c].title
static char hd_paths[BMAPPLE3_HARD_DISKS][300];

const char *bmapple3_card_title(int card)
{
	return card >= 0 && card < BMAPPLE3_CARDS ? card_titles(card) : "";
}

int bmapple3_card_named(const char *name)
{
	int c;
	for (c = 1; c < BMAPPLE3_CARDS; c++)
		if (strcmp(name, card_names(c)) == 0)
			return c;
	return 0;
}

/* The card in slot SLOT (1-4) by the settings (slot1= to slot4=). */
int bmapple3_slot_card(int slot)
{
	char name[8];
	snprintf(name, sizeof name, "slot%d", slot);
	return bmapple3_card_named(bmapple3_option(name, ""));
}

static int load_card_rom(const char *file, uint8_t *rom, int size)
{
	char path[300];
	FILE *f;
	size_t n;
	bmapple3_card_path(path, sizeof path, "roms", file);
	f = fopen(path, "rb");
	if (f == NULL)
		return -1;
	n = fread(rom, 1, (size_t) size, f);
	fclose(f);
	return n == (size_t) size ? 0 : -1;
}

static char card_problem[120];

/* Puts the cards in their slots (the Apple III is then switched on
   afresh). A hard disk without a hard-disk card gets the CFFA in slot 1. */
static void install_cards(void)
{
	static uint8_t rom[8192];
	int slot, have_hd = FALSE, u, size;
	card_problem[0] = '\0';
	/* all out first: one hard-disk card at a time */
	for (slot = 1; slot <= 4; slot++)
		a3_slot_set(slot, NULL, NULL, 0);
	for (slot = 1; slot <= 4; slot++) {
		int c = bmapple3_slot_card(slot);
		if (c == 0 || (cards[c].hd && have_hd))
			continue;
		size = cards[c].rom_size;
		if (size && (load_card_rom(cards[c].rom, rom, size) != 0 ||
		             (cards[c].rom2 && load_card_rom(cards[c].rom2, rom + size, size) != 0))) {
			snprintf(card_problem, sizeof card_problem, "The %s needs roms/%s%s%s",
			         cards[c].title, cards[c].rom, cards[c].rom2 ? " and " : "",
			         cards[c].rom2 ? cards[c].rom2 : "");
			printf("BMApple3: no roms/%s%s%s for the %s\n", cards[c].rom, cards[c].rom2 ? " or " : "",
			       cards[c].rom2 ? cards[c].rom2 : "", cards[c].title);
			continue;
		}
		if (cards[c].rom2)
			size *= 2;
		if (a3_slot_set(slot, cards[c].name, size ? rom : NULL, size) == 0) {
			if (cards[c].hd)
				have_hd = TRUE;
			printf("BMApple3: %s card in slot %d\n", cards[c].title, slot);
		}
	}
	for (u = 0; u < BMAPPLE3_HARD_DISKS; u++) {
		char name[8];
		const char *path;
		snprintf(name, sizeof name, "hd%d", u + 1);
		path = bmapple3_option(name, "");
		hd_paths[u][0] = '\0';
		if (!path[0] || !have_hd)
			continue;
		if (a3_hd_mount(u, path, bmapple3_write_protect()) == 0) {
			snprintf(hd_paths[u], sizeof hd_paths[u], "%s", path);
			printf("BMApple3: hard disk %d: %s\n", u + 1, path);
		} else {
			printf("BMApple3: cannot use the hard disk %s (a raw image of 512-byte "
			       "sectors is needed, or a MAME CHD that isn't compressed)\n", path);
		}
	}
}

const char *bmapple3_card_problem(void)
{
	return card_problem;
}

void bmapple3_set_slot_card(int slot, int card)
{
	char name[8];
	if (slot < 1 || slot > 4 || card < 0 || card >= BMAPPLE3_CARDS)
		return;
	snprintf(name, sizeof name, "slot%d", slot);
	if (cards[card].hd) {
		int s;
		/* one hard-disk card */
		for (s = 1; s <= 4; s++)
			if (s != slot && cards[bmapple3_slot_card(s)].hd)
				bmapple3_set_slot_card(s, 0);
	}
	bmapple3_save_setting(name, card_names(card));
	if (have_rom) {
		install_cards();
		power_on();
	}
}

int bmapple3_cffa_slot(void)
{
	int slot;
	for (slot = 1; slot <= 4; slot++)
		if (cards[bmapple3_slot_card(slot)].hd)
			return slot;
	return 0;
}

const char *bmapple3_hard_disk(int unit)
{
	if (unit < 0 || unit >= BMAPPLE3_HARD_DISKS || a3_hd_name(unit) == NULL)
		return "";
	return hd_paths[unit];
}

int bmapple3_set_hard_disk(int unit, const char *path)
{
	char name[8];
	struct stat st;
	if (unit < 0 || unit >= BMAPPLE3_HARD_DISKS)
		return -1;
	snprintf(name, sizeof name, "hd%d", unit + 1);
	if (path != NULL && (stat(path, &st) != 0 || S_ISDIR(st.st_mode)))
		return -1;
	bmapple3_save_setting(name, path ? path : "");
	/* a hard disk needs a card for it: the CFFA in slot 1 if it has none */
	if (path != NULL && bmapple3_cffa_slot() == 0) {
		bmapple3_set_slot_card(1, 1);
	} else if (have_rom) {
		install_cards();
		power_on();
	}
	return path == NULL || bmapple3_hard_disk(unit)[0] ? 0 : -1;
}

/* ---- Saved states ------------------------------------------------------ */

/* Ten slots, states/state0.a3s to state9.a3s on the card: the whole Apple
   III (a3_state_save), with the paths of the disks in its drives. */
static void state_file(int n, char *path, size_t size)
{
	char name[24];
	snprintf(name, sizeof name, "state%d.a3s", n);
	bmapple3_card_path(path, (unsigned) size, "states", name);
}

int bmapple3_state_exists(int n)
{
	char path[300];
	struct stat st;
	state_file(n, path, sizeof path);
	return stat(path, &st) == 0;
}

int bmapple3_save_state(int n)
{
	char path[300], dir[300];
	struct stat st;
	if (!have_rom)
		return -1;
	bmapple3_card_path(dir, sizeof dir, "states", "");
	mkdir(dir, 0777);
	state_file(n, path, sizeof path);
	printf("BMApple3: saving %s\n", path);
	if (a3_state_save(path) != 0 || stat(path, &st) != 0 || st.st_size == 0) {
		unlink(path);
		return -1;
	}
	return 0;
}

/* The front end's record of the drives and hard disks, and the settings,
   from what the core has after a state is loaded. */
static void disks_from_core(void)
{
	int d, u;
	for (d = 0; d < BMAPPLE3_DRIVES; d++) {
		const char *now = a3_disk_path(d);
		snprintf(disk_paths[d], sizeof disk_paths[d], "%s", now ? now : "");
		save_disk_setting(d);
	}
	for (u = 0; u < BMAPPLE3_HARD_DISKS; u++) {
		char name[8];
		const char *now = a3_hd_name(u);
		snprintf(hd_paths[u], sizeof hd_paths[u], "%s", now ? now : "");
		snprintf(name, sizeof name, "hd%d", u + 1);
		bmapple3_save_setting(name, hd_paths[u]);
	}
}

/* Loads the state in PATH: the memory and cards it was saved with are put
   in first (the settings with them). Returns 0, -1 (not a state, or a
   card's ROM missing: nothing changed) or -2 (damaged: the Apple III has
   been switched on afresh). */
int bmapple3_load_state_file(const char *path)
{
	char state_cards[5][16], text[8];
	int ram_kb, slot, rc;
	if (!have_rom || a3_state_info(path, &ram_kb, state_cards) != 0)
		return -1;
	printf("BMApple3: loading %s\n", path);
	bmapple3_release_keys();
	for (slot = 1; slot <= 4; slot++) {
		const char *now = a3_slot_card(slot);
		if (strcmp(now ? now : "", state_cards[slot]) != 0)
			break;
	}
	if (slot <= 4) {
		/* other cards: the state's, with their ROMs */
		for (slot = 1; slot <= 4; slot++) {
			char name[8];
			snprintf(name, sizeof name, "slot%d", slot);
			bmapple3_save_setting(name, state_cards[slot]);
		}
		install_cards();
		for (slot = 1; slot <= 4; slot++) {
			const char *now = a3_slot_card(slot);
			if (strcmp(now ? now : "", state_cards[slot]) != 0) {
				printf("BMApple3: the state needs a card whose ROM isn't there\n");
				power_on();
				return -1;
			}
		}
	}
	if (ram_kb != bmapple3_ram()) {
		snprintf(text, sizeof text, "%d", ram_kb);
		bmapple3_save_setting("ram", text);
	}
	rc = a3_state_load(path);
	disks_from_core();
	pace_restart = TRUE;
	if (rc == -3)
		return -2;
	return rc == 0 ? 0 : -1;
}

int bmapple3_load_state(int n)
{
	char path[300];
	state_file(n, path, sizeof path);
	return bmapple3_load_state_file(path);
}

/* The disks of last time, back in their drives. */
static void restore_disks(void)
{
	int d;
	for (d = 0; d < BMAPPLE3_DRIVES; d++) {
		char name[8];
		const char *path;
		snprintf(name, sizeof name, "disk%d", d + 1);
		path = bmapple3_option(name, "");
		if (path[0] && a3_mount(d, path, bmapple3_write_protect()) == 0) {
			snprintf(disk_paths[d], sizeof disk_paths[d], "%s", path);
			printf("BMApple3: %s in drive .D%d\n", path, d + 1);
		}
	}
}

static int turbo;

int bmapple3_turbo(void)
{
	return turbo;
}

void bmapple3_set_turbo(int on)
{
	turbo = on != 0;
}

void bmapple3_screen_text(char *out, size_t size)
{
	char *p;
	a3_screen_text(out, (int) size);
	/* no trailing spaces */
	for (p = out; *p; ) {
		char *eol = strchr(p, '\n'), *q;
		if (eol == NULL)
			break;
		q = eol;
		while (q > p && q[-1] == ' ')
			q--;
		if (q != eol)
			memmove(q, eol, strlen(eol) + 1);
		p = q + 1;
	}
}

/* ---- Speed --------------------------------------------------------------- */

static int speed_percent = 100;

int bmapple3_speed_percent(void)
{
	return speed_percent;
}

/* ---- Disk activity -------------------------------------------------------- */

static int disk_activity = -1;

int bmapple3_disk_activity(void)
{
	if (disk_activity < 0)
		disk_activity = bmapple3_setting_on("disk_activity", TRUE);
	return disk_activity;
}

void bmapple3_set_disk_activity(int on)
{
	disk_activity = on != 0;
	bmapple3_save_setting("disk_activity", on ? "1" : "0");
}

/* ---- Files ---------------------------------------------------------------- */

/* The core keeps a disk's tracks in memory as the Apple III writes them;
   they go back to the image once the drive's motor has stopped (and before
   the Pi reboots), and everything is pushed out to the card. */
static void sync_files(int all)
{
	int d, fd;
	if (all || a3_disk_active() < 0)
		for (d = 0; d < BMAPPLE3_DRIVES; d++) {
			const char *now;
			a3_flush(d);
			/* saved as a .woz instead: that is the drive's disk now */
			now = a3_disk_path(d);
			if (now != NULL && disk_paths[d][0] && strcmp(now, disk_paths[d]) != 0) {
				snprintf(disk_paths[d], sizeof disk_paths[d], "%s", now);
				save_disk_setting(d);
			}
		}
	a3_slots_flush();
	bmapple3_serial_flush();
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

static int is_disk_image(const char *path)
{
	return has_ext(path, ".dsk") || has_ext(path, ".do") || has_ext(path, ".po")
	    || has_ext(path, ".woz") || has_ext(path, ".nib");
}

/* The web UI's "start this file": a disk goes in the built-in drive and
   the Apple III starts from it. */
static void autostart(const char *path)
{
	static char buf[620];
	/* A file on a USB stick goes in as the card's folder for the stick
	   ("/USB:/x.dsk", fswrap.c), as the menu has it. */
	path = bmapple3_menu_path(path, buf, sizeof buf);
	printf("Web UI: starting %s\n", path);
	if (has_ext(path, ".a3s")) {
		if (bmapple3_load_state_file(path) != 0)
			osd_notify("That state can't be loaded");
		return;
	}
	if (!is_disk_image(path)) {
		osd_notify("Only disk images and states can be started");
		return;
	}
	if (bmapple3_set_disk(0, path) != 0) {
		osd_notify("Cannot open that disk image");
		return;
	}
	bmapple3_reset(TRUE);
	osd_notify("Starting from the disk in .D1");
}

/* ---- Requests from the web UI ------------------------------------------ */

static volatile int request_power = -1;   /* 0 reboot, 1 power off */
static volatile int request_coldstart = FALSE;
static char autostart_path[600];
static volatile int request_autostart = FALSE;

void bmapple3_request_power(int power_off)
{
	request_power = power_off ? 1 : 0;
}

void bmapple3_request_coldstart(void)
{
	request_coldstart = TRUE;
}

/* Called by the web UI ("start this file"), on core 0: the emulator takes
   it up between frames. One at a time. */
void emu_autostart_interrupt(const char *path)
{
	if (request_autostart)
		return;
	snprintf(autostart_path, sizeof autostart_path, "%s", path);
	__sync_synchronize();
	request_autostart = TRUE;
}

int bmapple3_pending_requests(void)
{
	return request_power >= 0 || request_coldstart || request_autostart
	       || bmapple3_job_pending();
}

static void power(int off)
{
	printf("%s\n", off ? "Shutting down" : "Rebooting");
	sync_files(TRUE);
	if (off)
		host_power_off();
	else
		host_reboot();
}

static void handle_requests(void)
{
	if (request_autostart) {
		__sync_synchronize();
		if (have_rom)
			autostart(autostart_path);
		request_autostart = FALSE;
	}
	if (request_coldstart) {
		request_coldstart = FALSE;
		printf("Web UI: restart\n");
		if (have_rom)
			bmapple3_reset(TRUE);
	}
	bmapple3_do_jobs(JOBS_RUNNING);
	if (request_power >= 0) {
		int off = request_power;
		request_power = -1;
		power(off);
	}
}

/* The updater takes the screen, or gives it back. */
void bmapple3_updating(int on)
{
	updating = on;
	clear_framebuffer();
	apply_view();
}

static double last_sync_time;

void bmapple3_idle(void)
{
	double now = host_time();
	if (updating) {
		bmapple3_refuse_captures();
		bmapple3_do_jobs(JOBS_UPDATING);
		if (request_power >= 0)
			power(request_power);
		return;
	}
	bmapple3_feed_silence();
	if (now - last_sync_time >= 1.0) {
		last_sync_time = now;
		sync_files(FALSE);
		bmapple3_check_usb_sticks();
	}
	bmapple3_refuse_captures();
	bmapple3_do_jobs(JOBS_MENU);
	if (request_power >= 0)
		handle_requests();
}

/* ---- The loop ------------------------------------------------------------- */

static void show_network_address(void)
{
	static int shown;
	char address[32];
	if (shown || !bmapple3_setting_on("webui", TRUE))
		return;
	if (host_network_address(address, sizeof(address))) {
		char text[64];
		snprintf(text, sizeof(text), "Web UI: http://%s/", address);
		osd_notify(text);
		shown = TRUE;
	}
}

static int in_menu;
static int pace_restart = TRUE;
static double last_second;
static uint64_t us_at_second;

static void open_menu(void)
{
	in_menu = TRUE;
	bmapple3_release_keys();
	bmapple3_menu();
	in_menu = FALSE;
	pace_restart = TRUE;
	apply_view();
	bmapple3_screen_copy(TRUE);
	last_second = host_time();
	us_at_second = a3_time_us();
}

static void show(void)
{
	int w, h;
	double aspect;
	bmapple3_sound_frame();
	bmapple3_screen_copy(FALSE);
	bmapple3_screen_view(&w, &h, &aspect);
	if (bmapple3_disk_activity() && a3_disk_active() >= 0) {
		char text[8];
		snprintf(text, sizeof text, ".D%d", a3_disk_active() + 1);
		osd_draw_disk_status(fb_pixels, fb_pitch_px, w, h, text, TRUE, FALSE);
	}
	osd_draw_notification(fb_pixels, fb_pitch_px, w, h);
	host_video_present(FALSE);
}

/* The SD card and USB sticks, every 10 s in which they were read or written
   (circle_fatfs_sectorcache_patch.diff; not in the PC simulator). The Apple III
   waits for each read and write, and a small write takes a card about as
   long as a much bigger one, so those of one sector are counted. The log's
   own few writes don't make a line by themselves, or it would never stop.
   From BMAtariST. */
#ifndef BMAPPLE3_HOST_LIBC
void fatfs_disk_stats(unsigned long long stats[9]);

static void report_card(double now)
{
	static unsigned long long last[9];
	static double since;
	static int slowest_second = 1000;
	unsigned long long total[9], d[9];
	int i;
	if (speed_percent > 0 && speed_percent < slowest_second)
		slowest_second = speed_percent;
	if (now - since < 10.0)
		return;
	fatfs_disk_stats(total);
	for (i = 0; i < 9; i++) {
		d[i] = total[i] - last[i];
		last[i] = total[i];
	}
	if (d[2] != 0 || d[4] > 10)
		printf("card: %llu reads (%llu cached), %llu KB in %.2f s; "
		       "%llu writes (%llu of one sector), %llu KB in %.2f s, slowest %.0f ms; "
		       "Apple III at %d%% or more\n",
		       d[0], d[1], d[2] / 2, d[3] / 1e6,
		       d[4], d[5], d[6] / 2, d[7] / 1e6, total[8] / 1e3, slowest_second);
	since = now;
	slowest_second = 1000;
}
#else
static void report_card(double now)
{
	(void) now;
}
#endif

static void once_a_second(void)
{
	double now = host_time();
	static int seconds;
	if (now - last_second < 1.0)
		return;
	if (!in_menu) {
		double emulated = (double) (a3_time_us() - us_at_second) / 1e6;
		speed_percent = (int) (emulated / (now - last_second) * 100.0 + 0.5);
	}
	if (++seconds % 10 == 0 && !in_menu)
		printf("BMApple3: speed %d%%%s\n", speed_percent, turbo ? " (turbo)" : "");
	if (getenv("BMAPPLE3_DEBUG_PC")) {
		printf("BMApple3: PC %04x speed %d%%\n", a3_pc(), speed_percent);
		a3_debug_dump();
	}
	last_second = now;
	us_at_second = a3_time_us();
	match_display_rate();
	sync_files(FALSE);
	report_card(now);
	bmapple3_check_usb_sticks();
	show_network_address();
}

/* Keeps the Apple III to real time: each frame is due 1/59.94 s after the
   last, counted from when counting (re)started. */
static void keep_to_real_time(void)
{
	static double t0;
	static long frames;
	double now = host_time(), due;
	if (turbo) {
		pace_restart = TRUE;
		return;
	}
	if (pace_restart) {
		pace_restart = FALSE;
		t0 = now;
		frames = 0;
		return;
	}
	frames++;
	due = t0 + frames / A3_RATE;
	if (now - due > 0.25 || due - now > 0.25) {
		/* far behind (the Pi was busy) or ahead: start counting again */
		pace_restart = TRUE;
		return;
	}
	while ((now = host_time()) < due) {
		double left = due - now;
		host_sleep_us(left > 0.002 ? 2000 : (unsigned) (left * 1e6) + 1);
	}
}

static void no_rom(void)
{
	char text[400];
	char path[300];
	bmapple3_card_path(path, sizeof path, "roms", bmapple3_rom_name());
	snprintf(text, sizeof text,
	         "The Apple III's boot ROM isn't on the card.\n\n"
	         "Put apple3.rom (4096 bytes, in MAME's apple3.zip) in the "
	         "card's roms folder:\n%s\n\nF12: menu", path);
	osd_open();
	osd_info("No Boot ROM", text);
	osd_close();
}

void bmapple3_main(void)
{
	int pitch;
	char path[300];

	/* Each line to the log as it is written: a crash then loses none of
	   them (newlib buffers stdout otherwise, flushed once a second). */
	setvbuf(stdout, NULL, _IOLBF, 0);

	if (host_video_init(BMAPPLE3_FB_W, BMAPPLE3_FB_H, &fb_pixels, &pitch) != 0) {
		printf("BMApple3: no display\n");
		for (;;)
			host_sleep_us(1000000);
	}
	fb_pitch_px = pitch / 2;
	bmapple3_profiles_start();
	clear_framebuffer();
	bmapple3_screen_init(fb_pixels, fb_pitch_px);
	apply_view();
	host_display_match_rate(60.0);
	measure_refresh_rate();
	machine_rate = 60.0;

	/* An update waiting on the card shows its screen before the Apple III
	   starts, and reboots if it is installed (src/update/). */
	update_run_if_pending();

	bmapple3_sound_open();

	bmapple3_card_path(path, sizeof path, "disks", "");
	mkdir(path, 0777);
	bmapple3_card_path(path, sizeof path, "roms", "");
	mkdir(path, 0777);
	bmapple3_card_path(path, sizeof path, "harddisks", "");
	mkdir(path, 0777);

	have_rom = bmapple3_load_rom(rom) == 0;
	while (!have_rom) {
		no_rom();
		open_menu();
		/* what the menu closed for; most of it needs the ROM */
		handle_requests();
		have_rom = bmapple3_load_rom(rom) == 0;
	}
	a3_init(rom, bmapple3_ram());
	restore_disks();
	/* a hard disk set and no card for it: the CFFA card in slot 1 */
	if (bmapple3_cffa_slot() == 0 && (bmapple3_option("hd1", "")[0] || bmapple3_option("hd2", "")[0]))
		bmapple3_save_setting("slot1", "cffa2");
	install_cards();
	a3_set_documented_timing(documented_timing());
	if (documented_timing())
		printf("BMApple3: hardware-documented CPU timing (timing=documented)\n");
	a3_power_on();
	apply_view();
	printf("BMApple3: %s\n", bmapple3_machine_text());
	if (bmapple3_profiles_message()[0] != '\0')
		osd_notify(bmapple3_profiles_message());

	last_second = host_time();
	us_at_second = a3_time_us();
	for (;;) {
		int frames = turbo ? 4 : 1;
		if (bmapple3_read_input()) {
			open_menu();
			continue;
		}
		while (frames--) {
			a3_run_frame();
			bmapple3_serial_frame();
		}
		show();
		if (bmapple3_do_captures())
			pace_restart = TRUE;
		once_a_second();
		handle_requests();
		host_yield();
		keep_to_real_time();
	}
}
