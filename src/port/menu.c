/*
 * menu.c - the BMApple3 menu.
 *
 * F12, a gamepad's Home button or Select+Start open it. The Apple III's
 * disks, saved states, memory and joystick, and BMApple3's own settings (video, sound,
 * network, power), kept in bmapple3.cfg.
 *
 * From BMCoco's, BMApple2's and BMAtariST's menu.c.
 *
 * This file is part of BMApple3, a bare metal Apple III emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

#include "../host.h"
#include "bmapple3.h"
#include "media.h"
#include "osd.h"
#include "profiles.h"
#include "videomode.h"

#ifndef BMAPPLE3_VERSION
#define BMAPPLE3_VERSION "dev"
#endif

#define WPA_CONFIG "wpa_supplicant.conf"

/* Something changed that only takes effect after a reboot. */
static int reboot_needed;

/* Where the file browser was last for each kind of file ("" until it's
   first used). */
static char disk_dir[256];

/* ---- Settings ---------------------------------------------------------- */

static void save_setting(const char *name, const char *value)
{
	if (!host_option_set(name, value) || !host_options_save())
		osd_message("Cannot save bmapple3.cfg", TRUE);
}

static void save_setting_int(const char *name, int value)
{
	char text[16];
	snprintf(text, sizeof(text), "%d", value);
	save_setting(name, text);
}

static int setting_on(const char *name, int default_value)
{
	return bmapple3_setting_on(name, default_value);
}

static unsigned check(int on)
{
	return OSD_ITEM_CHECK | (on ? OSD_ITEM_CHECKED : 0);
}

static void power(int off)
{
	bmapple3_request_power(off);
	bmapple3_idle();
}

static const char *base_name(const char *path)
{
	const char *slash = strrchr(path, '/');
	return slash ? slash + 1 : path;
}

/* Starts the file browser in the folder last used (DIR_STATE), or DIR on
   the card. */
static int browse(const char *title, char *dir_state, size_t dir_size, const char *dir,
                  const char *const exts[], char *path, size_t size)
{
	if (dir_state[0] == '\0')
		bmapple3_card_path(dir_state, dir_size, dir, "");
#ifdef BMAPPLE3_DESKTOP
	/* the computer's own file dialog: any folder, any drive */
	return host_choose_file(title, dir_state, dir_size, exts, path, size);
#else
	return osd_browse(title, dir_state, dir_size, exts, path, size);
#endif
}

/* ---- Disks ----------------------------------------------------------------- */

/* Hard disk images for the CFFA card: raw images of 512-byte sectors. */
static const char *const hd_exts[] = {"hdv", "po", "img", "hd", "chd", NULL};
static char hd_dir[256];

static const char *const hd_names[BMAPPLE3_HARD_DISKS] = {"Hard Disk 1", "Hard Disk 2"};

static void hard_disk_menu(int unit)
{
	enum { H_INSERT, H_EJECT };
	int sel = 1;
	for (;;) {
		const char *name = bmapple3_hard_disk(unit);
		struct osd_item items[] = {
			{"Image", name[0] ? base_name(name) : "(none)", OSD_ITEM_LABEL, -1},
			{"Choose an Image...", NULL, OSD_ITEM_SUBMENU, H_INSERT},
			{"Take It Out", NULL, 0, H_EJECT},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"A raw image of 512-byte sectors, or", NULL, OSD_ITEM_LABEL, -1},
			{"MAME's .chd if it isn't compressed. A", NULL, OSD_ITEM_LABEL, -1},
			{"change starts the Apple III afresh.", NULL, OSD_ITEM_LABEL, -1},
		};
		char path[512];
		int chosen = osd_menu(hd_names[unit], items, sizeof items / sizeof items[0], &sel);
		switch (chosen) {
		case H_INSERT:
			if (!browse("Choose a Hard Disk", hd_dir, sizeof hd_dir, "harddisks", hd_exts, path,
			            sizeof path))
				break;
			if (bmapple3_set_hard_disk(unit, path) != 0) {
				if (bmapple3_card_problem()[0])
					osd_message(bmapple3_card_problem(), TRUE);
				else
					osd_message("Cannot use that image: is it a raw one?", TRUE);
			}
			return;
		case H_EJECT:
			bmapple3_set_hard_disk(unit, NULL);
			return;
		default:
			return;
		}
		if (osd_closing())
			return;
	}
}

static const char *const drive_names[BMAPPLE3_DRIVES] = {
	"Built-in Drive .D1", "Drive .D2", "Drive .D3", "Drive .D4"
};

static void drive_menu(int drive)
{
	enum { D_INSERT, D_EJECT };
	int sel = 1;
	for (;;) {
		const char *name = bmapple3_disk(drive);
		struct osd_item items[] = {
			{"Disk", name[0] ? base_name(name) : "(empty)", OSD_ITEM_LABEL, -1},
			{"Insert a Disk...", NULL, OSD_ITEM_SUBMENU, D_INSERT},
			{"Eject", NULL, 0, D_EJECT},
		};
		char path[512];
		int chosen = osd_menu(drive_names[drive], items, sizeof items / sizeof items[0], &sel);
		switch (chosen) {
		case D_INSERT:
			if (!browse("Insert a Disk", disk_dir, sizeof disk_dir, "disks", bmapple3_floppy_exts, path,
			            sizeof path))
				break;
			if (bmapple3_set_disk(drive, path) != 0)
				osd_message("Cannot use that disk image.", TRUE);
			return;
		case D_EJECT:
			bmapple3_set_disk(drive, NULL);
			return;
		default:
			return;
		}
		if (osd_closing())
			return;
	}
}

/* Returns TRUE if the Apple III was started again (the menu then closes). */
static int disks_menu(void)
{
	enum { D_BOOT = 10, D_PROTECT, D_HD };
	int sel = 0;
	for (;;) {
		int i, n = 0, chosen;
		struct osd_item items[16];
		for (i = 0; i < BMAPPLE3_DRIVES; i++) {
			const char *d = bmapple3_disk(i);
			items[n++] = (struct osd_item){drive_names[i], d[0] ? base_name(d) : "(empty)",
			                               OSD_ITEM_SUBMENU, i};
		}
		for (i = 0; i < BMAPPLE3_HARD_DISKS; i++) {
			const char *d = bmapple3_hard_disk(i);
			items[n++] = (struct osd_item){hd_names[i], d[0] ? base_name(d) : "(none)",
			                               OSD_ITEM_SUBMENU, D_HD + i};
		}
		items[n++] = (struct osd_item){"Start from the Disk in .D1", NULL, 0, D_BOOT};
		items[n++] = (struct osd_item){"Write-Protect Disks Put In", NULL,
		                               check(bmapple3_write_protect()), D_PROTECT};
		items[n++] = (struct osd_item){"", NULL, OSD_ITEM_LABEL, -1};
		items[n++] = (struct osd_item){"The Apple III starts SOS from the disk", NULL,
		                               OSD_ITEM_LABEL, -1};
		items[n++] = (struct osd_item){"in its built-in drive, .D1. Disks are", NULL,
		                               OSD_ITEM_LABEL, -1};
		items[n++] = (struct osd_item){"140K images in the card's disks folder.", NULL,
		                               OSD_ITEM_LABEL, -1};
		chosen = osd_menu("Disks", items, n, &sel);
		if (chosen < 0)
			return FALSE;
		if (chosen == D_BOOT) {
			bmapple3_reset(TRUE);
			return TRUE;
		}
		if (chosen == D_PROTECT) {
			bmapple3_set_write_protect(!bmapple3_write_protect());
			continue;
		}
		if (chosen >= D_HD) {
			hard_disk_menu(chosen - D_HD);
			if (osd_closing())
				return FALSE;
			continue;
		}
		drive_menu(chosen);
		if (osd_closing())
			return FALSE;
	}
}

/* ---- Machine ------------------------------------------------------------------ */

/* Returns TRUE if the Apple III started again. */
static int machine_menu(void)
{
	enum { M_RAM, M_TURBO, M_ALPHA, M_SERIAL, M_ROM, M_SLOT = 10 };
	static const char *const rom_files[] = {"apple3.rom", "soshdboot.bin", NULL};
	static const char *const rom_names[] = {
		"Apple III (apple3.rom)", "SOSHDBOOT: hard disk (soshdboot.bin)", NULL
	};
	int sel = 0, restarted = FALSE;
	for (;;) {
		static const char *const rams[] = {"128K", "256K", "512K", NULL};
		static const int kbs[] = {128, 256, 512};
		char ram[16], serial_text[48];
		struct osd_item items[] = {
			{"Memory", ram, OSD_ITEM_SUBMENU, M_RAM},
			{"Slot 1", bmapple3_card_title(bmapple3_slot_card(1)), OSD_ITEM_SUBMENU, M_SLOT + 1},
			{"Slot 2", bmapple3_card_title(bmapple3_slot_card(2)), OSD_ITEM_SUBMENU, M_SLOT + 2},
			{"Slot 3", bmapple3_card_title(bmapple3_slot_card(3)), OSD_ITEM_SUBMENU, M_SLOT + 3},
			{"Slot 4", bmapple3_card_title(bmapple3_slot_card(4)), OSD_ITEM_SUBMENU, M_SLOT + 4},
			{"Serial Port", serial_text, OSD_ITEM_SUBMENU, M_SERIAL},
			{"Boot ROM", bmapple3_rom_name(), OSD_ITEM_SUBMENU, M_ROM},
			{"Alpha Lock (Caps Lock)", NULL, check(bmapple3_alpha_lock()), M_ALPHA},
			{"Turbo (as fast as it goes)", NULL, check(bmapple3_turbo()), M_TURBO},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"A change of memory or card starts the", NULL, OSD_ITEM_LABEL, -1},
			{"Apple III afresh. Cards' ROMs are in", NULL, OSD_ITEM_LABEL, -1},
			{"the roms folder (see roms/README.txt).", NULL, OSD_ITEM_LABEL, -1},
			{"SOSHDBOOT starts SOS from a hard disk", NULL, OSD_ITEM_LABEL, -1},
			{"when Alpha Lock is off at power-on.", NULL, OSD_ITEM_LABEL, -1},
		};
		int chosen, i, current = 1;
		const char *serial = bmapple3_serial_setting();
		snprintf(ram, sizeof ram, "%dK", bmapple3_ram());
		snprintf(serial_text, sizeof serial_text, "%s",
		         strncmp(serial, "listen:", 7) == 0 ? serial
		         : strncmp(serial, "tcp:", 4) == 0 ? serial + 4
		         : strcmp(serial, "printer") == 0 ? "Printer (file)" : "None");
		chosen = osd_menu("Machine", items, sizeof items / sizeof items[0], &sel);
		switch (chosen) {
		case M_RAM:
			for (i = 0; i < 3; i++)
				if (kbs[i] == bmapple3_ram())
					current = i;
			i = osd_choose("Memory", rams, current);
			if (i >= 0 && kbs[i] != bmapple3_ram()) {
				bmapple3_set_ram(kbs[i]);
				restarted = TRUE;
			}
			break;
		case M_ROM:
			current = strcmp(bmapple3_rom_name(), rom_files[1]) == 0;
			i = osd_choose("Boot ROM", rom_names, current);
			if (i >= 0 && strcmp(rom_files[i], bmapple3_rom_name()) != 0) {
				if (bmapple3_set_boot_rom(rom_files[i]) != 0) {
					char text[160];
					snprintf(text, sizeof text,
					         "roms/%s isn't on the card (it is in MAME's apple3.zip).",
					         rom_files[i]);
					osd_message(text, TRUE);
				} else {
					restarted = TRUE;
				}
			}
			break;
		case M_TURBO:
			bmapple3_set_turbo(!bmapple3_turbo());
			break;
		case M_ALPHA:
			bmapple3_set_alpha_lock(!bmapple3_alpha_lock());
			break;
		case M_SERIAL: {
			static const char *const kinds[] = {
				"None", "Printer (printer/serial.txt)", "Network: Connect to...",
				"Network: Wait on a Port (ADTPro)...", NULL
			};
			int k = strncmp(serial, "listen:", 7) == 0 ? 3 : strncmp(serial, "tcp:", 4) == 0 ? 2
			        : strcmp(serial, "printer") == 0 ? 1 : 0;
			i = osd_choose("Serial Port", kinds, k);
			if (i == 0) {
				bmapple3_set_serial("none");
			} else if (i == 1) {
				bmapple3_set_serial("printer");
			} else if (i == 2) {
				char where[120];
				snprintf(where, sizeof where, "%s",
				         strncmp(serial, "tcp:", 4) == 0 ? serial + 4 : "192.168.1.10:1977");
				if (osd_edit("Server (host:port)", where, sizeof where, FALSE) && where[0]) {
					char value[128];
					snprintf(value, sizeof value, "tcp:%s", where);
					bmapple3_set_serial(value);
				}
			} else if (i == 3) {
				char port[16];
				snprintf(port, sizeof port, "%s",
				         strncmp(serial, "listen:", 7) == 0 ? serial + 7 : "1977");
				if (osd_edit("Port", port, sizeof port, FALSE) && atoi(port) > 0) {
					char value[32];
					snprintf(value, sizeof value, "listen:%d", atoi(port));
					bmapple3_set_serial(value);
				}
			}
			break;
		}
		case M_SLOT + 1: case M_SLOT + 2: case M_SLOT + 3: case M_SLOT + 4: {
			const char *cards[BMAPPLE3_CARDS + 1];
			int slot = chosen - M_SLOT;
			for (i = 0; i < BMAPPLE3_CARDS; i++)
				cards[i] = bmapple3_card_title(i);
			cards[BMAPPLE3_CARDS] = NULL;
			i = osd_choose("Card", cards, bmapple3_slot_card(slot));
			if (i >= 0 && i != bmapple3_slot_card(slot)) {
				bmapple3_set_slot_card(slot, i);
				if (bmapple3_card_problem()[0])
					osd_message(bmapple3_card_problem(), TRUE);
				restarted = TRUE;
			}
			break;
		}
		default:
			return restarted;
		}
		if (osd_closing())
			return restarted;
	}
}

/* ---- Joystick ----------------------------------------------------------- */

static void joystick_menu(void)
{
	int sel = 0;
	for (;;) {
		const char *names[JOY_SOURCES + 1];
		struct osd_item items[] = {
			{"Joystick", bmapple3_joystick_source_name(bmapple3_joystick_source()),
			 OSD_ITEM_SUBMENU, 0},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"The Apple III's joysticks (ports A and", NULL, OSD_ITEM_LABEL, -1},
			{"B both): a gamepad's left stick or", NULL, OSD_ITEM_LABEL, -1},
			{"d-pad; A and B are its two buttons.", NULL, OSD_ITEM_LABEL, -1},
		};
		int chosen = osd_menu("Joystick", items, sizeof items / sizeof items[0], &sel), i;
		if (chosen < 0)
			return;
		for (i = 0; i < JOY_SOURCES; i++)
			names[i] = bmapple3_joystick_source_name(i);
		names[JOY_SOURCES] = NULL;
#ifdef BMAPPLE3_DESKTOP
		names[3] = NULL;   /* no GPIO joysticks on a computer */
#endif
		i = osd_choose("Joystick", names, bmapple3_joystick_source());
		if (i >= 0)
			bmapple3_set_joystick_source(i);
		if (osd_closing())
			return;
	}
}

/* ---- Video -------------------------------------------------------------- */

/* The picture's height as a percentage of the screen's (the scale option):
   less for a TV that cuts off the edges (overscan). From BMCoco. */
static int screen_size(void)
{
	double scale = host_option_double("scale", 1.0);
	if (scale <= 0.1 || scale > 1.0)
		scale = 1.0;
	return (int) (scale * 100.0 + 0.5);
}

static void choose_screen_size(void)
{
	static const char *const choices[] = {
		"100%: fill the screen", "95%", "90%", "85%", "80%", NULL
	};
	static const int sizes[] = {100, 95, 90, 85, 80};
	int size = screen_size(), current = 0, k, i;
	char text[16];
	for (k = 1; k < 5; k++) {
		int d = sizes[k] - size, best = sizes[current] - size;
		if ((d < 0 ? -d : d) < (best < 0 ? -best : best))
			current = k;
	}
	i = osd_choose("Screen Size", choices, current);
	if (i < 0)
		return;
	snprintf(text, sizeof text, "%d.%02d", sizes[i] / 100, sizes[i] % 100);
	save_setting("scale", text);
	bmapple3_video_settings_changed();
}

/* The Pi Zero to 4: the firmware sets the mode as it boots (videomode.c).
   Returns TRUE if it is rebooting. */
static int video_mode_menu(void)
{
	char why[64];
	int i;
	if (bmapple3_video_mode_legacy()
	    && !osd_confirm("Video Mode", "Your config.txt sets the display's mode itself. "
	                    "Move it to video.txt, for this menu to change?"))
		return FALSE;
	i = osd_choose("Video Mode", bmapple3_video_modes(), bmapple3_video_mode());
	if (i < 0)
		return FALSE;
	if (!bmapple3_set_video_mode(i, why, sizeof why)) {
		osd_message(why, TRUE);
		return FALSE;
	}
	if (!bmapple3_video_mode_waits())
		return FALSE;
	if (!osd_confirm("Video Mode", "The display changes to this mode after a reboot. "
	                 "Reboot now?"))
		return FALSE;
	power(0);
	return TRUE;
}

static void video_menu(void)
{
	enum { V_SIZE, V_RESOLUTION, V_SHADER, V_CURVATURE, V_SMOOTH, V_ACTIVITY, V_PALETTE };
	/* The Pi 5 only: its firmware ignores hdmi_mode (from BMA800XL). */
	static const char *const resolutions[] = {"auto", "1920x1080", "1280x720", NULL};
	static const char *const resolution_names[] = {"Auto", "1920x1080", "1280x720", NULL};
	const char *const *modes = bmapple3_video_modes();
	int sel = 0;
	for (;;) {
		const char *res = host_option("resolution", "auto");
		int res_index = 0, n_items, k;
		char size_text[8], mode_text[40];
		snprintf(size_text, sizeof size_text, "%d%%", screen_size());
		for (k = 0; resolutions[k] != NULL; k++)
			if (strcmp(res, resolutions[k]) == 0)
				res_index = k;
		struct osd_item items[] = {
			{"Screen Size", size_text, OSD_ITEM_SUBMENU, V_SIZE},
			{"Mode", mode_text, OSD_ITEM_SUBMENU, V_RESOLUTION},
			{"CRT Effect (reboot)", NULL, check(setting_on("crt_shader", FALSE)), V_SHADER},
			{"CRT Curvature (reboot)", NULL, check(setting_on("crt_curvature", FALSE)), V_CURVATURE},
			{"Smooth Scaling (reboot)", NULL, check(setting_on("smooth", FALSE)), V_SMOOTH},
			{"Show Disk Lights", NULL, check(bmapple3_disk_activity()), V_ACTIVITY},
			{"Monitor", bmapple3_palette_name(bmapple3_palette()), OSD_ITEM_SUBMENU, V_PALETTE},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"If your TV cuts off the edges, make", NULL, OSD_ITEM_LABEL, -1},
			{"the Screen Size smaller.", NULL, OSD_ITEM_LABEL, -1},
		};
		int chosen, i;
		n_items = sizeof(items) / sizeof(items[0]);
#ifdef BMAPPLE3_DESKTOP
		/* the window: no TV to fit, no Pi shader; F11 for full screen */
		items[0] = items[5];
		items[1] = items[6];
		items[2] = (struct osd_item){"", NULL, OSD_ITEM_LABEL, -1};
		items[3] = (struct osd_item){"F11 or Alt+Enter: full screen.", NULL, OSD_ITEM_LABEL, -1};
		n_items = 4;
#endif
		if (modes != NULL) {
			int mode = bmapple3_video_mode();
			snprintf(mode_text, sizeof mode_text, "%s%s", mode >= 0 ? modes[mode] : "Other",
			         bmapple3_video_mode_waits() ? " (reboot)" : "");
		} else {
			snprintf(mode_text, sizeof mode_text, "%s", resolution_names[res_index]);
		}
		if (modes == NULL && !(host_display_caps() & HOST_DISPLAY_SIZE) && n_items > 4) {
			/* The Pi 5 without video_driver=kms: it can't be chosen. */
			for (k = 1; k < n_items - 1; k++)
				items[k] = items[k + 1];
			n_items--;
		}
		chosen = osd_menu("Video", items, n_items, &sel);
		switch (chosen) {
		case V_SIZE:
			choose_screen_size();
			break;
		case V_PALETTE: {
			const char *names[BMAPPLE3_PALETTES + 1];
			for (k = 0; k < BMAPPLE3_PALETTES; k++)
				names[k] = bmapple3_palette_name(k);
			names[BMAPPLE3_PALETTES] = NULL;
			i = osd_choose("Monitor", names, bmapple3_palette());
			if (i >= 0)
				bmapple3_set_palette(i);
			break;
		}
		case V_ACTIVITY:
			save_setting("disk_activity", bmapple3_disk_activity() ? "0" : "1");
			bmapple3_set_disk_activity(!bmapple3_disk_activity());
			break;
		case V_RESOLUTION:
			if (modes != NULL) {
				if (video_mode_menu())
					return;
				break;
			}
			i = osd_choose("Video Mode", resolution_names, res_index);
			if (i >= 0 && i != res_index) {
				save_setting("resolution", resolutions[i]);
				bmapple3_display_mode_changed();
			}
			break;
		case V_CURVATURE:
			save_setting("crt_curvature", setting_on("crt_curvature", FALSE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		case V_SHADER:
			save_setting("crt_shader", setting_on("crt_shader", FALSE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		case V_SMOOTH:
			save_setting("smooth", setting_on("smooth", FALSE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		default:
			return;
		}
	}
}

/* ---- Sound ---------------------------------------------------------------- */

static void sound_menu(void)
{
	enum { S_VOLUME, S_OUTPUT };
	static const char *const volumes[] = {
		"100%", "90%", "80%", "70%", "60%", "50%", "40%", "30%", "20%", "10%", "Off", NULL
	};
	static const char *const outputs[] = {"auto", "hdmi", "analog"};
	static const char *const output_names[] = {"Automatic", "HDMI", "Headphone jack", NULL};
	int sel = 0;
	for (;;) {
		const char *out = host_option("audio_out", "auto");
		int out_index = strcmp(out, "hdmi") == 0 ? 1
		                : strcmp(out, "analog") == 0 || strcmp(out, "headphones") == 0 ? 2 : 0;
		char volume[8];
		struct osd_item items[] = {
			{"Volume", volume, OSD_ITEM_SUBMENU, S_VOLUME},
			{"Output (reboot)", output_names[out_index], OSD_ITEM_SUBMENU, S_OUTPUT},
		};
		int chosen, i;
		if (bmapple3_volume() == 0)
			snprintf(volume, sizeof volume, "Off");
		else
			snprintf(volume, sizeof volume, "%d%%", bmapple3_volume());
#ifdef BMAPPLE3_DESKTOP
		chosen = osd_menu("Sound", items, 1, &sel);
#else
		chosen = osd_menu("Sound", items, sizeof(items) / sizeof(items[0]), &sel);
#endif
		if (chosen == S_VOLUME) {
			i = osd_choose("Volume", volumes, (100 - bmapple3_volume() + 5) / 10);
			if (i >= 0)
				bmapple3_set_volume(100 - i * 10);
			continue;
		}
		if (chosen != S_OUTPUT)
			return;
		i = osd_choose("Sound Output", output_names, out_index);
		if (i >= 0 && i != out_index) {
			save_setting("audio_out", outputs[i]);
			reboot_needed = TRUE;
		}
	}
}

/* ---- Network --------------------------------------------------------------- */

/* The Wi-Fi network: its name, and its password (8 to 63 characters,
   written in quotes) or a key worked out from it (64 hex digits, written
   as they are: wifi_psk_raw), as wpa_supplicant.conf has them. From
   BMCoco and BMApple2. */
static char wifi_ssid[33], wifi_psk[65], wifi_country[3];
static int wifi_psk_raw;

static void wpa_path(char *path, size_t size)
{
	const char *root = bmapple3_sd_root();
	size_t len = strlen(root);
	snprintf(path, size, "%s%s%s", root, len > 0 && root[len - 1] == '/' ? "" : "/", WPA_CONFIG);
}

/* A value from wpa_supplicant.conf: in quotes up to the last one on the
   line, as wpa_supplicant reads it (so a password may have a " in it), or
   up to the end of the line. Returns whether it was in quotes. */
static int copy_quoted(char *dst, size_t size, const char *src)
{
	const char *end = src + strcspn(src, "\r\n");
	int quoted = FALSE;
	if (*src == '"') {
		const char *last;
		src++;
		for (last = end; last > src && last[-1] != '"'; last--)
			;
		if (last > src) {
			end = last - 1;
			quoted = TRUE;
		}
	} else {
		while (end > src && (end[-1] == ' ' || end[-1] == '\t'))
			end--;
	}
	if ((size_t) (end - src) >= size)
		end = src + size - 1;
	memcpy(dst, src, end - src);
	dst[end - src] = '\0';
	return quoted;
}

static void read_wifi_config(void)
{
	char path[256], line[160];
	FILE *f;
	wifi_ssid[0] = wifi_psk[0] = '\0';
	wifi_psk_raw = FALSE;
	strcpy(wifi_country, "US");
	wpa_path(path, sizeof(path));
	f = fopen(path, "r");
	if (f == NULL)
		return;
	while (fgets(line, sizeof(line), f) != NULL) {
		char *p = line + strspn(line, " \t");
		if (strncmp(p, "country=", 8) == 0)
			copy_quoted(wifi_country, sizeof(wifi_country), p + 8);
		else if (strncmp(p, "ssid=", 5) == 0 && wifi_ssid[0] == '\0')
			copy_quoted(wifi_ssid, sizeof(wifi_ssid), p + 5);
		else if (strncmp(p, "psk=", 4) == 0 && wifi_psk[0] == '\0')
			wifi_psk_raw = !copy_quoted(wifi_psk, sizeof(wifi_psk), p + 4);
	}
	fclose(f);
}

static int write_wifi_config(void)
{
	char path[256];
	FILE *f;
	wpa_path(path, sizeof(path));
	f = fopen(path, "w");
	if (f == NULL)
		return FALSE;
	fprintf(f, "country=%s\n\nnetwork={\n\tssid=\"%s\"\n", wifi_country, wifi_ssid);
	if (wifi_psk[0] != '\0' && wifi_psk_raw)
		fprintf(f, "\tpsk=%s\n\tkey_mgmt=WPA-PSK\n", wifi_psk);
	else if (wifi_psk[0] != '\0')
		fprintf(f, "\tpsk=\"%s\"\n\tkey_mgmt=WPA-PSK\n", wifi_psk);
	else
		fprintf(f, "\tkey_mgmt=NONE\n");
	fprintf(f, "}\n");
	return fclose(f) == 0;
}

static void edit_wifi(const char *title, char *value, size_t size, int secret)
{
	char text[64];
	snprintf(text, sizeof(text), "%s", value);
	if (osd_edit(title, text, size < sizeof(text) ? size : sizeof(text), secret)) {
		snprintf(value, size, "%s", text);
		if (value == wifi_psk)
			wifi_psk_raw = FALSE;     /* typed: a password */
		if (write_wifi_config())
			reboot_needed = TRUE;
		else
			osd_message("Cannot write " WPA_CONFIG, TRUE);
	}
}

static int compare_signal(const void *a, const void *b)
{
	return ((const struct host_wifi_ap *) b)->signal - ((const struct host_wifi_ap *) a)->signal;
}

/* Returns 1 if a network was chosen, 2 if it also needs a password. */
static int scan_wifi(void)
{
	enum { MAX_APS = 20 };
	static struct host_wifi_ap aps[MAX_APS];
	static char signal[MAX_APS][16];
	struct osd_item items[MAX_APS];
	int n, i, sel = 0, chosen;

	osd_message("Scanning for Wi-Fi networks...", FALSE);
	n = host_wifi_scan(aps, MAX_APS);
	if (n < 0) {
		if (osd_confirm("Wi-Fi is Off", "Switch to Wi-Fi and reboot?")) {
			save_setting("network", "wifi");
			power(0);
		}
		return 0;
	}
	if (n == 0) {
		osd_message("No Wi-Fi networks found.", TRUE);
		return 0;
	}
	qsort(aps, n, sizeof(aps[0]), compare_signal);
	for (i = 0; i < n; i++) {
		snprintf(signal[i], sizeof(signal[i]), "%s%d", aps[i].secure ? "* " : "", aps[i].signal);
		items[i] = (struct osd_item){aps[i].ssid, signal[i], 0, i};
	}
	chosen = osd_menu("Choose a Wi-Fi Network", items, n, &sel);
	if (chosen < 0)
		return 0;
	if (!aps[chosen].secure || strcmp(wifi_ssid, aps[chosen].ssid) != 0) {
		wifi_psk[0] = '\0';
		wifi_psk_raw = FALSE;
	}
	snprintf(wifi_ssid, sizeof(wifi_ssid), "%s", aps[chosen].ssid);
	if (!write_wifi_config()) {
		osd_message("Cannot write " WPA_CONFIG, TRUE);
		return 0;
	}
	save_setting("network", "wifi");
	reboot_needed = TRUE;
	return aps[chosen].secure && wifi_psk[0] == '\0' ? 2 : 1;
}

/* The network clock's line in the Network menu (from BMA800XL). */
static char clock_text[40];
static double next_clock_check;

static int clock_changed(void)
{
	char text[sizeof clock_text];
	enum host_clock_state state;
	unsigned retry;
	int minute;
	if (host_time() < next_clock_check)
		return FALSE;
	next_clock_check = host_time() + 0.5;
	state = host_clock_status(&minute, &retry);
	if (minute >= 0)
		snprintf(text, sizeof text, "%02d:%02d%s", minute / 60, minute % 60,
		         state == HOST_CLOCK_SYNCING ? " (syncing...)" : "");
	else if (state == HOST_CLOCK_SYNCING)
		strcpy(text, "Syncing...");
	else if (state == HOST_CLOCK_IDLE && retry > 0)
		snprintf(text, sizeof text, "Not set (retry in %u min)", (retry + 59) / 60);
	else
		strcpy(text, "Not set");
	if (strcmp(text, clock_text) == 0)
		return FALSE;
	strcpy(clock_text, text);
	return TRUE;
}

static void sync_clock(void)
{
	unsigned retry;
	int minute;
	switch (host_clock_status(&minute, &retry)) {
	case HOST_CLOCK_IDLE: host_clock_sync(); break;
	case HOST_CLOCK_OFF: osd_message("Networking is off.", TRUE); break;
	case HOST_CLOCK_WAITING: osd_message("Waiting for the network.", TRUE); break;
	case HOST_CLOCK_SYNCING: break;   /* the menu says so */
	}
}

static void network_menu(void)
{
	enum { N_DEVICE, N_SCAN, N_SSID, N_PASSWORD, N_COUNTRY, N_WEBUI, N_PIN, N_TIMEZONE,
	       N_SYNC, N_REBOOT };
	static const char *const devices[] = {"off", "ethernet", "wifi", NULL};
	static const char *const device_names[] = {"Off", "Ethernet", "Wi-Fi", NULL};
	int sel = 2;
	for (;;) {
		char status[64], tz[16];
		const char *net = host_option("network", "off");
		const char *pin = host_option("webui_pin", "");
		int device = strcmp(net, "ethernet") == 0 ? 1 : strcmp(net, "wifi") == 0 ? 2 : 0;
		int minutes = host_option_int("timezone", 0);
		int chosen, i;

		read_wifi_config();
		host_network_status(status, sizeof(status));
		if (minutes == 0)
			strcpy(tz, "UTC");
		else
			snprintf(tz, sizeof(tz), "UTC%+d", minutes / 60);
		{
			struct osd_item items[] = {
				{status, NULL, OSD_ITEM_LABEL, -1},
				{"", NULL, OSD_ITEM_LABEL, -1},
				{"Network", device_names[device], OSD_ITEM_SUBMENU, N_DEVICE},
				{"Scan for Wi-Fi Networks", NULL, OSD_ITEM_SUBMENU, N_SCAN},
				{"Wi-Fi Network", wifi_ssid[0] ? wifi_ssid : "(none)", OSD_ITEM_SUBMENU, N_SSID},
				{"Wi-Fi Password", wifi_psk[0] ? "********" : "(none)", OSD_ITEM_SUBMENU, N_PASSWORD},
				{"Wi-Fi Country", wifi_country, OSD_ITEM_SUBMENU, N_COUNTRY},
				{"Web UI", NULL, check(setting_on("webui", TRUE)), N_WEBUI},
				{"Web UI PIN", pin[0] ? pin : "(none)", OSD_ITEM_SUBMENU, N_PIN},
				{"Time Zone", tz, OSD_ITEM_SUBMENU, N_TIMEZONE},
				{"Sync Time Now", clock_text, 0, N_SYNC},
				{"", NULL, OSD_ITEM_LABEL, -1},
				{"Changes apply after a reboot.", NULL, OSD_ITEM_LABEL, -1},
				{"Reboot Now", NULL, 0, N_REBOOT},
			};
			next_clock_check = 0.0;
			clock_changed();
			osd_menu_watch(clock_changed);
			chosen = osd_menu("Network", items, sizeof(items) / sizeof(items[0]), &sel);
			osd_menu_watch(NULL);
		}
		switch (chosen) {
		case N_DEVICE:
			i = osd_choose("Network", device_names, device);
			if (i >= 0 && i != device) {
				save_setting("network", devices[i]);
				reboot_needed = TRUE;
			}
			break;
		case N_SCAN:
			if (scan_wifi() == 2) {
				wifi_psk[0] = '\0';
				edit_wifi("Wi-Fi Password", wifi_psk, sizeof(wifi_psk), TRUE);
			}
			break;
		case N_SSID:
			edit_wifi("Wi-Fi Network Name", wifi_ssid, sizeof(wifi_ssid), FALSE);
			break;
		case N_PASSWORD:
			wifi_psk[0] = '\0';
			edit_wifi("Wi-Fi Password (blank: none)", wifi_psk, sizeof(wifi_psk), TRUE);
			break;
		case N_COUNTRY:
			edit_wifi("Two Letter Country Code", wifi_country, sizeof(wifi_country), FALSE);
			break;
		case N_WEBUI:
			save_setting("webui", setting_on("webui", TRUE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		case N_PIN: {
			char text[9];
			snprintf(text, sizeof(text), "%s", pin);
			if (osd_edit("Web UI PIN (blank: none)", text, sizeof(text), FALSE)) {
				save_setting("webui_pin", text);
				reboot_needed = TRUE;
			}
			break;
		}
		case N_TIMEZONE: {
			static char labels[27][8];
			static const char *zones[28];
			int h, current = 12;
			for (h = -12; h <= 14; h++) {
				if (h == 0)
					strcpy(labels[h + 12], "UTC");
				else
					snprintf(labels[h + 12], sizeof(labels[0]), "UTC%+d", h);
				zones[h + 12] = labels[h + 12];
				if (h * 60 == minutes)
					current = h + 12;
			}
			zones[27] = NULL;
			h = osd_choose("Time Zone", zones, current);
			if (h >= 0 && h != current) {
				save_setting_int("timezone", (h - 12) * 60);
				reboot_needed = TRUE;
			}
			break;
		}
		case N_SYNC:
			sync_clock();
			break;
		case N_REBOOT:
			power(0);
			return;
		default:
			return;
		}
	}
}

/* ---- Saved states --------------------------------------------------------- */

#define STATE_SLOTS 10

/* "Slot 2: 2026-10-20 19:31", or "Slot 2: (empty)". */
static void state_label(int slot, char *text, size_t size)
{
	char path[256], name[24];
	struct stat st;
	snprintf(name, sizeof name, "state%d.a3s", slot);
	bmapple3_card_path(path, sizeof path, "states", name);
	if (stat(path, &st) == 0) {
		struct tm *t = localtime(&st.st_mtime);
		if (t != NULL)
			snprintf(text, size, "Slot %d: %04d-%02d-%02d %02d:%02d", slot, t->tm_year + 1900,
			         t->tm_mon + 1, t->tm_mday, t->tm_hour, t->tm_min);
		else
			snprintf(text, size, "Slot %d: saved", slot);
	} else {
		snprintf(text, size, "Slot %d: (empty)", slot);
	}
}

/* Returns TRUE if a state was loaded (the menu then closes). */
static int states_menu(int load)
{
	char labels[STATE_SLOTS][48];
	const char *choices[STATE_SLOTS + 1];
	int i, rc;
	for (i = 0; i < STATE_SLOTS; i++) {
		state_label(i, labels[i], sizeof labels[i]);
		choices[i] = labels[i];
	}
	choices[STATE_SLOTS] = NULL;
	i = osd_choose(load ? "Load State" : "Save State", choices, 0);
	if (i < 0)
		return FALSE;
	if (load) {
		if (!bmapple3_state_exists(i)) {
			osd_message("That slot is empty.", TRUE);
			return FALSE;
		}
		rc = bmapple3_load_state(i);
		if (rc == -2) {
			osd_message("That state is damaged: the Apple III starts afresh.", TRUE);
			return TRUE;
		}
		if (rc != 0) {
			osd_message("That state can't be loaded (from another version of "
			            "BMApple3, or a card's ROM is missing).", TRUE);
			return FALSE;
		}
		return TRUE;
	}
	if (bmapple3_save_state(i) != 0)
		osd_message("Cannot save the state on the SD card.", TRUE);
	else
		osd_notify("State saved");
	return FALSE;
}

/* ---- Information ----------------------------------------------------------- */

static void about(void)
{
	char text[900], status[64];
	int w, h;
	host_display_size(&w, &h);
	host_network_status(status, sizeof(status));
	snprintf(text, sizeof(text),
	         "BMApple3 " BMAPPLE3_VERSION "\n"
#ifdef BMAPPLE3_DESKTOP
	         "Apple III emulator for macOS, Windows and Linux.\n\n"
#else
	         "Bare metal Apple III emulator for the Raspberry Pi.\n\n"
#endif
	         "Emulation: MAME's Apple /// driver (BSD), by Nathan\n"
	         "Woods and R. Belmont; GSSquared's 6502 and disk code\n"
	         "(GPL), by Jawaid Bazyar.\n"
	         "Based on BMTRS80, BMTI994A, BMAtariST, BMApple2,\n"
	         "BMCoco, BMA800XL and BMC64.\n\n"
	         "Machine: %s\n"
	         "Speed: %d%% of the real machine's\n"
	         "Display: %dx%d %.2f Hz\n"
	         "Network: %s",
	         bmapple3_machine_text(), bmapple3_speed_percent(), w, h, bmapple3_refresh_rate(),
	         status);
	osd_info("About BMApple3", text);
}

static void offer_reboot(void)
{
	if (osd_confirm("Reboot?", "Settings changed that need a reboot."))
		power(0);
}

/* ---- Profiles -------------------------------------------------------------- */

/* Chooses a profile: with OTHERS, not Main nor the one running (those can't
   be deleted). Returns FALSE for none. */
static int choose_profile(const char *title, int others, struct bmapple3_profile *chosen)
{
	static struct bmapple3_profile list[PROFILES_MAX];
	struct osd_item items[PROFILES_MAX];
	const char *running = bmapple3_profile_running()->id;
	int n_all = bmapple3_profiles_list(list), n = 0, sel = 0, i;
	for (i = 0; i < n_all; i++) {
		int is_running = strcmp(list[i].id, running) == 0;
		if (others && (is_running || strcmp(list[i].id, PROFILE_MAIN) == 0))
			continue;
		if (is_running)
			sel = n;
		items[n++] = (struct osd_item) {list[i].name, is_running ? "running" : NULL, 0, i};
	}
	i = osd_menu(title, items, n, &sel);
	if (i < 0)
		return FALSE;
	*chosen = list[i];
	return TRUE;
}

static void profiles_menu(void)
{
	enum { P_SWITCH, P_NEW, P_RENAME, P_DELETE };
	int sel = 0;
	for (;;) {
		static struct bmapple3_profile list[PROFILES_MAX];
		const struct bmapple3_profile *running = bmapple3_profile_running();
		int is_main = strcmp(running->id, PROFILE_MAIN) == 0;
		int can_delete = bmapple3_profiles_list(list) > (is_main ? 1 : 2);
		struct osd_item items[] = {
			{"Switch to (reboot)", running->name, OSD_ITEM_SUBMENU, P_SWITCH},
			{"New from the Settings Now", NULL, OSD_ITEM_SUBMENU, P_NEW},
			{"Rename This Profile", NULL, is_main ? OSD_ITEM_LABEL : OSD_ITEM_SUBMENU, P_RENAME},
			{"Delete a Profile", NULL, can_delete ? OSD_ITEM_SUBMENU : OSD_ITEM_LABEL, P_DELETE},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Each is an Apple III with its own", NULL, OSD_ITEM_LABEL, -1},
			{"memory, cards, boot ROM, disks, serial", NULL, OSD_ITEM_LABEL, -1},
			{"port, joystick and monitor. The rest", NULL, OSD_ITEM_LABEL, -1},
			{"(video, sound, network) and the saved", NULL, OSD_ITEM_LABEL, -1},
			{"states are the same in all.", NULL, OSD_ITEM_LABEL, -1},
		};
		struct bmapple3_profile p;
		char name[PROFILE_NAME_MAX + 1], text[160], why[120];
		int ok = TRUE;
		switch (osd_menu("Profiles", items, sizeof items / sizeof items[0], &sel)) {
		case P_SWITCH:
			if (!choose_profile("Switch to", FALSE, &p) || strcmp(p.id, running->id) == 0)
				break;
			snprintf(text, sizeof text, "Reboot as %s? What the Apple III has in memory is lost: "
			         "save your work first.", p.name);
			if (!osd_confirm("Switch Profile", text))
				break;
			ok = bmapple3_profile_switch(p.id, why, sizeof why);
			if (ok) {
				power(0);
				return;
			}
			break;
		case P_NEW:
			name[0] = '\0';
			if (osd_edit("Name of the New Profile", name, sizeof name, FALSE) && name[0]) {
				ok = bmapple3_profile_create(name, why, sizeof why);
				if (ok) {
					snprintf(text, sizeof text, "The Apple III now runs as %s.", name);
					osd_message(text, TRUE);
				}
			}
			break;
		case P_RENAME:
			snprintf(name, sizeof name, "%s", running->name);
			if (osd_edit("Profile Name", name, sizeof name, FALSE) && name[0])
				ok = bmapple3_profile_rename(running->id, name, why, sizeof why);
			break;
		case P_DELETE:
			if (!choose_profile("Delete a Profile", TRUE, &p))
				break;
			snprintf(text, sizeof text, "Delete %s? Its disk images are kept.", p.name);
			if (osd_confirm("Delete Profile", text))
				ok = bmapple3_profile_delete(p.id, why, sizeof why);
			break;
		default:
			return;
		}
		if (!ok)
			osd_message(why, TRUE);
		if (osd_closing())
			return;
	}
}

/* ---- Main menu ---------------------------------------------------------------- */

void bmapple3_menu(void)
{
	enum { M_DISKS, M_RESET, M_POWER_CYCLE, M_SAVE, M_LOAD, M_MACHINE, M_PROFILES, M_JOYSTICK, M_VIDEO,
	       M_SOUND, M_NETWORK, M_ABOUT, M_REBOOT, M_OFF };
	static int sel = 0;
	char title[48], speed[48];

	snprintf(title, sizeof(title), "BMApple3 %s", BMAPPLE3_VERSION);
	reboot_needed = FALSE;
	osd_open();
	for (;;) {
		struct osd_item items[] = {
			{"Disks", NULL, OSD_ITEM_SUBMENU, M_DISKS},
			{"Reset (CTRL-RESET)", NULL, 0, M_RESET},
			{"Switch the Apple III Off and On", NULL, 0, M_POWER_CYCLE},
			{"Save State", NULL, OSD_ITEM_SUBMENU, M_SAVE},
			{"Load State", NULL, OSD_ITEM_SUBMENU, M_LOAD},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Machine", bmapple3_machine_text(), OSD_ITEM_SUBMENU, M_MACHINE},
			{"Profiles", bmapple3_profile_running()->name, OSD_ITEM_SUBMENU, M_PROFILES},
			{"Joystick", NULL, OSD_ITEM_SUBMENU, M_JOYSTICK},
			{"Video", NULL, OSD_ITEM_SUBMENU, M_VIDEO},
			{"Sound", NULL, OSD_ITEM_SUBMENU, M_SOUND},
			{"Network", NULL, OSD_ITEM_SUBMENU, M_NETWORK},
			{"About", NULL, OSD_ITEM_SUBMENU, M_ABOUT},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Reboot", NULL, 0, M_REBOOT},
			{"Shut Down", NULL, 0, M_OFF},
			{speed, NULL, OSD_ITEM_LABEL, -1},
		};
		int n_items = sizeof(items) / sizeof(items[0]);
		int chosen, leave = FALSE;
#ifdef BMAPPLE3_DESKTOP
		/* no Network (the computer's own), and Quit for Reboot and Shut Down */
		{
			int k;
			for (k = 11; k < n_items - 1; k++)
				items[k] = items[k + 1];
			n_items--;
			items[13] = (struct osd_item){"Quit", NULL, 0, M_OFF};
			for (k = 14; k < n_items - 1; k++)
				items[k] = items[k + 1];
			n_items--;
		}
#endif
		snprintf(speed, sizeof speed, "Running at %d%% of full speed.",
		         bmapple3_speed_percent());
		chosen = osd_menu(title, items, n_items, &sel);
		switch (chosen) {
		case M_DISKS: leave = disks_menu(); break;
		case M_RESET: bmapple3_reset(FALSE); leave = TRUE; break;
		case M_POWER_CYCLE: bmapple3_reset(TRUE); leave = TRUE; break;
		case M_SAVE: states_menu(FALSE); leave = TRUE; break;
		case M_LOAD: leave = states_menu(TRUE); break;
		case M_MACHINE: leave = machine_menu(); break;
		case M_PROFILES: profiles_menu(); break;
		case M_JOYSTICK: joystick_menu(); break;
		case M_VIDEO: video_menu(); break;
		case M_SOUND: sound_menu(); break;
		case M_NETWORK: network_menu(); break;
		case M_ABOUT: about(); break;
		case M_REBOOT:
			if (osd_confirm("Reboot", "Reboot BMApple3?"))
				power(0);
			break;
		case M_OFF:
#ifdef BMAPPLE3_DESKTOP
			if (osd_confirm("Quit", "Quit BMApple3?"))
#else
			if (osd_confirm("Shut Down", "Shut down? It's then safe to switch off."))
#endif
				power(1);
			break;
		default:
			leave = TRUE;
			break;
		}
		if (leave || osd_closing() || bmapple3_pending_requests())
			break;
	}
	if (reboot_needed && !osd_closing())
		offer_reboot();
	osd_close();
}
