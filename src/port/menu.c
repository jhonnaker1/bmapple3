/*
 * menu.c - the BMTI994A menu.
 *
 * F12, a gamepad's Home button or Select+Start open it. Everything about
 * the emulated TI (the cartridge, the disks, saved states, the console ROM,
 * the TV standard, the peripherals, the joysticks) and BMTI994A's own
 * settings (video, sound, network, power), all kept in bmti994a.cfg.
 *
 * From BMCoco's, BMApple2's and BMAtariST's menu.c.
 *
 * This file is part of BMTI994A, a bare metal TI-99/4A emulator for the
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
#include "bmti994a.h"
#include "osd.h"
#include "ti_machine.h"

#ifndef BMTI994A_VERSION
#define BMTI994A_VERSION "dev"
#endif

#define WPA_CONFIG "wpa_supplicant.conf"

/* Something changed that only takes effect after a reboot. */
static int reboot_needed;

/* Where the file browser was last for each kind of file ("" until it's
   first used). */
static char cart_dir[256], disk_dir[256];

/* ---- Settings ---------------------------------------------------------- */

static void save_setting(const char *name, const char *value)
{
	if (!host_option_set(name, value) || !host_options_save())
		osd_message("Cannot save bmti994a.cfg", TRUE);
}

static void save_setting_int(const char *name, int value)
{
	char text[16];
	snprintf(text, sizeof(text), "%d", value);
	save_setting(name, text);
}

static int setting_on(const char *name, int default_value)
{
	return bmti994a_setting_on(name, default_value);
}

static unsigned check(int on)
{
	return OSD_ITEM_CHECK | (on ? OSD_ITEM_CHECKED : 0);
}

static void power(int off)
{
	bmti994a_request_power(off);
	bmti994a_idle();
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
		bmti994a_card_path(dir_state, dir_size, dir, "");
	return osd_browse(title, dir_state, dir_size, exts, path, size);
}

/* ---- The cartridge ---------------------------------------------------------- */

static const char *const cart_exts[] = {"ctg", "bin", NULL};

static const char *cartridge_text(void)
{
	const char *title = ti_cartridge_title();
	const char *path = ti_cartridge_path();
	if (path[0] == '\0')
		return "(none)";
	return title[0] ? title : base_name(path);
}

static int cartridge_menu(void)
{
	enum { C_INSERT, C_REMOVE };
	int sel = 1;
	for (;;) {
		struct osd_item items[] = {
			{"Cartridge", cartridge_text(), OSD_ITEM_LABEL, -1},
			{"Insert a Cartridge...", NULL, OSD_ITEM_SUBMENU, C_INSERT},
			{"Take the Cartridge Out", NULL, 0, C_REMOVE},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Cartridges are TI-99/Sim's .ctg files,", NULL, OSD_ITEM_LABEL, -1},
			{"or ROM files: name-C.bin (or -8 -9)", NULL, OSD_ITEM_LABEL, -1},
			{"with name-G.bin and name-D.bin, if the", NULL, OSD_ITEM_LABEL, -1},
			{"cartridge has them. The TI starts", NULL, OSD_ITEM_LABEL, -1},
			{"again with the cartridge.", NULL, OSD_ITEM_LABEL, -1},
		};
		char path[512];
		int chosen = osd_menu("Cartridge", items, sizeof items / sizeof items[0], &sel);
		switch (chosen) {
		case C_INSERT:
			if (!browse("Insert a Cartridge", cart_dir, sizeof cart_dir, "cartridges",
			            cart_exts, path, sizeof path))
				break;
			if (bmti994a_set_cartridge(path) != 0) {
				osd_message("That isn't a cartridge (or its files can't be read).", TRUE);
				break;
			}
			return TRUE;
		case C_REMOVE:
			bmti994a_set_cartridge(NULL);
			return TRUE;
		default:
			return FALSE;
		}
		if (osd_closing())
			return FALSE;
	}
}

/* ---- Disks ----------------------------------------------------------------- */

static const char *const disk_exts[] = {"dsk", "pc99", "hfe", "tidisk", NULL};

static void drive_menu(int drive)
{
	enum { D_INSERT, D_EJECT };
	int sel = 1;
	for (;;) {
		char title[32];
		const char *name = ti_disk_path(drive);
		struct osd_item items[] = {
			{"Disk", name[0] ? base_name(name) : "(empty)", OSD_ITEM_LABEL, -1},
			{"Insert a Disk...", NULL, OSD_ITEM_SUBMENU, D_INSERT},
			{"Eject", NULL, 0, D_EJECT},
		};
		char path[512];
		int chosen;
		snprintf(title, sizeof title, "Disk Drive DSK%d", drive + 1);
		chosen = osd_menu(title, items, sizeof items / sizeof items[0], &sel);
		switch (chosen) {
		case D_INSERT:
			if (!browse("Insert a Disk", disk_dir, sizeof disk_dir, "disks", disk_exts, path,
			            sizeof path))
				break;
			if (bmti994a_set_disk(drive, path) != 0)
				osd_message("Cannot use that disk image.", TRUE);
			return;
		case D_EJECT:
			bmti994a_set_disk(drive, NULL);
			return;
		default:
			return;
		}
		if (osd_closing())
			return;
	}
}

static void disks_menu(void)
{
	int sel = 0;
	for (;;) {
		const char *d[TI_DRIVES];
		int i, n = 0, chosen;
		struct osd_item items[12];
		for (i = 0; i < TI_DRIVES; i++) {
			static const char *const labels[TI_DRIVES] = {"DSK1", "DSK2", "DSK3"};
			d[i] = ti_disk_path(i);
			items[n++] = (struct osd_item){labels[i], d[i][0] ? base_name(d[i]) : "(empty)",
			                               OSD_ITEM_SUBMENU, i};
		}
		items[n++] = (struct osd_item){"", NULL, OSD_ITEM_LABEL, -1};
		if (ti_has_disk_controller()) {
			items[n++] = (struct osd_item){"Disks the TI writes to are written", NULL,
			                               OSD_ITEM_LABEL, -1};
			items[n++] = (struct osd_item){"back to the card two seconds later.", NULL,
			                               OSD_ITEM_LABEL, -1};
		} else {
			items[n++] = (struct osd_item){"There is no Disk Controller: copy its", NULL,
			                               OSD_ITEM_LABEL, -1};
			items[n++] = (struct osd_item){"ROM (disk.bin) to the roms folder, or", NULL,
			                               OSD_ITEM_LABEL, -1};
			items[n++] = (struct osd_item){"switch it on (Machine).", NULL, OSD_ITEM_LABEL, -1};
		}
		chosen = osd_menu("Disks", items, n, &sel);
		if (chosen < 0)
			return;
		drive_menu(chosen);
		if (osd_closing())
			return;
	}
}

/* ---- Machine ------------------------------------------------------------------ */

static const char *console_text(void)
{
	const char *path = bmti994a_default_console();
	int n;
	if (path == NULL)
		return "(none)";
	for (n = 0; n < bmti994a_console_count(); n++)
		if (strcmp(bmti994a_console_path(n), path) == 0)
			return bmti994a_console_name(n);
	return base_name(path);
}

/* Returns TRUE if the TI was started again. */
static int machine_menu(void)
{
	enum { M_CONSOLE, M_TV, M_SPEECH, M_DISK, M_ALPHA };
	static const char *const tvs[] = {"NTSC (59.94 Hz)", "PAL (50 Hz)", NULL};
	int sel = 0, restarted = FALSE;
	for (;;) {
		int speech = bmti994a_have_speech_rom(), disk = bmti994a_have_disk_rom();
		struct osd_item items[] = {
			{"Console ROM", console_text(), OSD_ITEM_SUBMENU, M_CONSOLE},
			{"TV Standard", tvs[setting_on("pal", FALSE)], OSD_ITEM_SUBMENU, M_TV},
			{speech ? "Speech Synthesizer" : "Speech (no spchrom.bin)", NULL,
			 speech ? check(setting_on("speech", TRUE)) : OSD_ITEM_LABEL, M_SPEECH},
			{disk ? "Disk Controller" : "Disk Controller (no ROM)", NULL,
			 disk ? check(setting_on("disk_controller", TRUE)) : OSD_ITEM_LABEL, M_DISK},
			{"Alpha Lock Down", NULL, check(bmti994a_alpha_lock()), M_ALPHA},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Changes here start the TI again. The", NULL, OSD_ITEM_LABEL, -1},
			{"ROMs are in the card's roms folder", NULL, OSD_ITEM_LABEL, -1},
			{"(roms/README.txt). Caps Lock is the", NULL, OSD_ITEM_LABEL, -1},
			{"TI's Alpha Lock.", NULL, OSD_ITEM_LABEL, -1},
		};
		const char *names[17];
		int chosen = osd_menu("Machine", items, sizeof items / sizeof items[0], &sel), i, n;
		switch (chosen) {
		case M_CONSOLE:
			n = bmti994a_console_count();
			if (n == 0) {
				osd_message("There are no console ROMs in the roms folder.", TRUE);
				break;
			}
			if (n > 16)
				n = 16;
			for (i = 0; i < n; i++)
				names[i] = bmti994a_console_name(i);
			names[n] = NULL;
			i = osd_choose("Console ROM", names, 0);
			if (i >= 0) {
				save_setting("console", bmti994a_console_path(i));
				bmti994a_restart_machine();
				restarted = TRUE;
			}
			break;
		case M_TV:
			i = osd_choose("TV Standard", tvs, setting_on("pal", FALSE));
			if (i >= 0 && i != setting_on("pal", FALSE)) {
				save_setting("pal", i ? "1" : "0");
				bmti994a_restart_machine();
				restarted = TRUE;
			}
			break;
		case M_SPEECH:
			save_setting("speech", setting_on("speech", TRUE) ? "0" : "1");
			bmti994a_restart_machine();
			restarted = TRUE;
			break;
		case M_DISK:
			save_setting("disk_controller", setting_on("disk_controller", TRUE) ? "0" : "1");
			bmti994a_restart_machine();
			restarted = TRUE;
			break;
		case M_ALPHA:
			bmti994a_set_alpha_lock(!bmti994a_alpha_lock());
			save_setting("alpha_lock", bmti994a_alpha_lock() ? "1" : "0");
			break;
		default:
			return restarted;
		}
		if (osd_closing())
			return restarted;
	}
}

/* ---- Joysticks ----------------------------------------------------------- */

static void joysticks_menu(void)
{
	int sel = 0;
	for (;;) {
		const char *names[JOY_SOURCES + 1];
		struct osd_item items[] = {
			{"Joystick 1", bmti994a_joystick_source_name(bmti994a_joystick_source(0)),
			 OSD_ITEM_SUBMENU, 0},
			{"Joystick 2", bmti994a_joystick_source_name(bmti994a_joystick_source(1)),
			 OSD_ITEM_SUBMENU, 1},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Gamepads: A or B fires, X is Space,", NULL, OSD_ITEM_LABEL, -1},
			{"Y and Start are Enter, the shoulder", NULL, OSD_ITEM_LABEL, -1},
			{"buttons type 1 and 2.", NULL, OSD_ITEM_LABEL, -1},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Most one player games use joystick 1.", NULL, OSD_ITEM_LABEL, -1},
		};
		int chosen = osd_menu("Joysticks", items, sizeof items / sizeof items[0], &sel), i;
		if (chosen < 0)
			return;
		for (i = 0; i < JOY_SOURCES; i++)
			names[i] = bmti994a_joystick_source_name(i);
		names[JOY_SOURCES] = NULL;
		i = osd_choose(chosen ? "Joystick 2" : "Joystick 1", names,
		               bmti994a_joystick_source(chosen));
		if (i >= 0)
			bmti994a_set_joystick_source(chosen, i);
		if (osd_closing())
			return;
	}
}

/* ---- Video -------------------------------------------------------------- */

static const char *vsync_mode(void)
{
	const char *mode = host_option("vsync", "auto");
	if (strcmp(mode, "on") == 0 || strcmp(mode, "1") == 0)
		return "On";
	if (strcmp(mode, "off") == 0 || strcmp(mode, "0") == 0)
		return "Off";
	return bmti994a_vsync_locked() ? "Auto (locked)" : "Auto (timer)";
}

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
	bmti994a_video_settings_changed();
}

static void video_menu(void)
{
	enum { V_SIZE, V_VSYNC, V_RESOLUTION, V_SHADER, V_CURVATURE, V_SMOOTH,
	       V_ACTIVITY, V_PALETTE, V_SPRITES };
	/* The Pi 5 only: its firmware ignores hdmi_mode (from BMA800XL). */
	static const char *const resolutions[] = {"auto", "1920x1080", "1280x720", NULL};
	static const char *const resolution_names[] = {"Auto", "1920x1080", "1280x720", NULL};
	int sel = 0;
	for (;;) {
		const char *res = host_option("resolution", "auto");
		int res_index = 0, n_items, k;
		char size_text[8];
		snprintf(size_text, sizeof size_text, "%d%%", screen_size());
		for (k = 0; resolutions[k] != NULL; k++)
			if (strcmp(res, resolutions[k]) == 0)
				res_index = k;
		struct osd_item items[] = {
			{"Screen Size", size_text, OSD_ITEM_SUBMENU, V_SIZE},
			{"Frame Lock", vsync_mode(), OSD_ITEM_SUBMENU, V_VSYNC},
			{"Resolution", resolution_names[res_index], OSD_ITEM_SUBMENU, V_RESOLUTION},
			{"CRT Effect (reboot)", NULL, check(setting_on("crt_shader", FALSE)), V_SHADER},
			{"CRT Curvature (reboot)", NULL, check(setting_on("crt_curvature", FALSE)), V_CURVATURE},
			{"Smooth Scaling (reboot)", NULL, check(setting_on("smooth", FALSE)), V_SMOOTH},
			{"Show Disk Activity", NULL, check(bmti994a_disk_activity()), V_ACTIVITY},
			{"Colours", bmti994a_palette_name(bmti994a_palette()), OSD_ITEM_SUBMENU, V_PALETTE},
			{"Four Sprites a Line (as the TI)", NULL, check(setting_on("sprite_limit", TRUE)),
			 V_SPRITES},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"If your TV cuts off the edges, make", NULL, OSD_ITEM_LABEL, -1},
			{"the Screen Size smaller. Without the", NULL, OSD_ITEM_LABEL, -1},
			{"sprite limit, games don't flicker.", NULL, OSD_ITEM_LABEL, -1},
		};
		int chosen, i;
		n_items = sizeof(items) / sizeof(items[0]);
		if (!host_display_resolution_choice()) {
			/* Resolution is only for the Pi 5 (with video_driver=kms). */
			for (k = 2; k < n_items - 1; k++)
				items[k] = items[k + 1];
			n_items--;
		}
		chosen = osd_menu("Video", items, n_items, &sel);
		switch (chosen) {
		case V_SIZE:
			choose_screen_size();
			break;
		case V_PALETTE: {
			const char *names[BMTI994A_PALETTES + 1];
			for (k = 0; k < BMTI994A_PALETTES; k++)
				names[k] = bmti994a_palette_name(k);
			names[BMTI994A_PALETTES] = NULL;
			i = osd_choose("Colours", names, bmti994a_palette());
			if (i >= 0)
				bmti994a_set_palette(i);
			break;
		}
		case V_SPRITES:
			save_setting("sprite_limit", setting_on("sprite_limit", TRUE) ? "0" : "1");
			ti_set_sprite_limit(setting_on("sprite_limit", TRUE));
			break;
		case V_ACTIVITY:
			save_setting("disk_activity", bmti994a_disk_activity() ? "0" : "1");
			bmti994a_set_disk_activity(!bmti994a_disk_activity());
			break;
		case V_RESOLUTION:
			i = osd_choose("Resolution", resolution_names, res_index);
			if (i >= 0 && i != res_index) {
				save_setting("resolution", resolutions[i]);
				bmti994a_display_mode_changed();
			}
			break;
		case V_CURVATURE:
			save_setting("crt_curvature", setting_on("crt_curvature", FALSE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		case V_VSYNC: {
			static const char *const choices[] = {
				"Automatic", "On: follow the display", "Off: keep exact time", NULL
			};
			static const char *const values[] = {"auto", "on", "off"};
			const char *mode = host_option("vsync", "auto");
			int current = strcmp(mode, "on") == 0 ? 1 : strcmp(mode, "off") == 0 ? 2 : 0;
			i = osd_choose("Frame Lock", choices, current);
			if (i >= 0) {
				save_setting("vsync", values[i]);
				bmti994a_video_settings_changed();
			}
			break;
		}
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
		if (bmti994a_volume() == 0)
			snprintf(volume, sizeof volume, "Off");
		else
			snprintf(volume, sizeof volume, "%d%%", bmti994a_volume());
		chosen = osd_menu("Sound", items, sizeof(items) / sizeof(items[0]), &sel);
		if (chosen == S_VOLUME) {
			i = osd_choose("Volume", volumes, (100 - bmti994a_volume() + 5) / 10);
			if (i >= 0)
				bmti994a_set_volume(100 - i * 10);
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

static char wifi_ssid[33], wifi_psk[64], wifi_country[3];

static void wpa_path(char *path, size_t size)
{
	const char *root = bmti994a_sd_root();
	size_t len = strlen(root);
	snprintf(path, size, "%s%s%s", root, len > 0 && root[len - 1] == '/' ? "" : "/", WPA_CONFIG);
}

static void copy_quoted(char *dst, size_t size, const char *src)
{
	const char *end;
	if (*src == '"')
		src++;
	end = strchr(src, '"');
	if (end == NULL)
		end = src + strcspn(src, "\r\n");
	if ((size_t) (end - src) >= size)
		end = src + size - 1;
	memcpy(dst, src, end - src);
	dst[end - src] = '\0';
}

static void read_wifi_config(void)
{
	char path[256], line[160];
	FILE *f;
	wifi_ssid[0] = wifi_psk[0] = '\0';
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
			copy_quoted(wifi_psk, sizeof(wifi_psk), p + 4);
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
	if (wifi_psk[0] != '\0')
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
	if (!aps[chosen].secure || strcmp(wifi_ssid, aps[chosen].ssid) != 0)
		wifi_psk[0] = '\0';
	snprintf(wifi_ssid, sizeof(wifi_ssid), "%s", aps[chosen].ssid);
	if (!write_wifi_config()) {
		osd_message("Cannot write " WPA_CONFIG, TRUE);
		return 0;
	}
	save_setting("network", "wifi");
	reboot_needed = TRUE;
	return aps[chosen].secure && wifi_psk[0] == '\0' ? 2 : 1;
}

static void network_menu(void)
{
	enum { N_DEVICE, N_SCAN, N_SSID, N_PASSWORD, N_COUNTRY, N_WEBUI, N_PIN, N_TIMEZONE, N_REBOOT };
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
				{"", NULL, OSD_ITEM_LABEL, -1},
				{"Changes apply after a reboot.", NULL, OSD_ITEM_LABEL, -1},
				{"Reboot Now", NULL, 0, N_REBOOT},
			};
			chosen = osd_menu("Network", items, sizeof(items) / sizeof(items[0]), &sel);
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
		case N_REBOOT:
			power(0);
			return;
		default:
			return;
		}
	}
}

/* ---- Saved states --------------------------------------------------------- */

/* Four slots, snapshots/state1.img to state4.img on the card: ti99sim's
   memory image files (the whole TI: memory, chips, CPU, the cartridge and
   the disks in the drives). */
#define STATE_SLOTS 4

static void state_path(int slot, char *path, size_t size)
{
	char name[24];
	snprintf(name, sizeof name, "state%d.img", slot + 1);
	bmti994a_card_path(path, size, "snapshots", name);
}

/* "Slot 2: 2026-10-20 19:31", or "Slot 2: (empty)". */
static void state_label(int slot, char *text, size_t size)
{
	char path[256];
	struct stat st;
	state_path(slot, path, sizeof path);
	if (stat(path, &st) == 0) {
		struct tm *t = localtime(&st.st_mtime);
		if (t != NULL)
			snprintf(text, size, "Slot %d: %04d-%02d-%02d %02d:%02d", slot + 1,
			         t->tm_year + 1900, t->tm_mon + 1, t->tm_mday, t->tm_hour, t->tm_min);
		else
			snprintf(text, size, "Slot %d: saved", slot + 1);
	} else {
		snprintf(text, size, "Slot %d: (empty)", slot + 1);
	}
}

/* Returns TRUE if a state was loaded (the menu then closes). */
static int states_menu(int load)
{
	char labels[STATE_SLOTS][48];
	const char *choices[STATE_SLOTS + 1];
	char path[256], dir[256];
	struct stat st;
	int i;
	for (i = 0; i < STATE_SLOTS; i++) {
		state_label(i, labels[i], sizeof labels[i]);
		choices[i] = labels[i];
	}
	choices[STATE_SLOTS] = NULL;
	i = osd_choose(load ? "Load State" : "Save State", choices, 0);
	if (i < 0)
		return FALSE;
	state_path(i, path, sizeof path);
	if (load) {
		if (stat(path, &st) != 0) {
			osd_message("That slot is empty.", TRUE);
			return FALSE;
		}
		printf("BMTI994A: loading %s\n", path);
		if (ti_load_state(path) != 0) {
			osd_message("That state can't be loaded.", TRUE);
			return FALSE;
		}
		printf("BMTI994A: state loaded\n");
		/* The cartridge and disks are the state's from now on. */
		bmti994a_save_setting("cartridge", ti_cartridge_path());
		for (i = 0; i < TI_DRIVES; i++) {
			char name[16];
			snprintf(name, sizeof name, "dsk%d", i + 1);
			bmti994a_save_setting(name, ti_disk_path(i));
		}
		return TRUE;
	}
	bmti994a_card_path(dir, sizeof dir, "snapshots", "");
	mkdir(dir, 0777);
	printf("BMTI994A: saving %s\n", path);
	if (ti_save_state(path) != 0 || stat(path, &st) != 0 || st.st_size == 0) {
		osd_message("Cannot save the state on the SD card.", TRUE);
	} else {
		printf("BMTI994A: state saved\n");
		osd_notify("State saved");
	}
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
	         "BMTI994A " BMTI994A_VERSION "\n"
	         "Bare metal TI-99/4A emulator for the Raspberry Pi.\n\n"
	         "Emulation: TI-99/Sim (GPL 2 or later), by Marc Rousseau.\n"
	         "Based on BMAtariST, BMApple2, BMCoco, BMA800XL and BMC64.\n\n"
	         "Machine: %s\n"
	         "Console: %s\n"
	         "Speed: %d%% of the real machine's\n"
	         "Display: %dx%d %.2f Hz, frames %s\n"
	         "Network: %s",
	         bmti994a_machine_text(), ti_console_title(), bmti994a_speed_percent(), w, h,
	         bmti994a_refresh_rate(), bmti994a_vsync_locked() ? "locked" : "timer paced",
	         status);
	osd_info("About BMTI994A", text);
}

static void offer_reboot(void)
{
	if (osd_confirm("Reboot?", "Settings changed that need a reboot."))
		power(0);
}

/* ---- Main menu ---------------------------------------------------------------- */

void bmti994a_menu(void)
{
	enum { M_CART, M_DISKS, M_SAVE, M_LOAD, M_RESTART, M_MACHINE, M_JOYSTICKS,
	       M_VIDEO, M_SOUND, M_NETWORK, M_ABOUT, M_REBOOT, M_OFF };
	static int sel = 0;
	char title[48], speed[48];

	snprintf(title, sizeof(title), "BMTI994A %s", BMTI994A_VERSION);
	reboot_needed = FALSE;
	osd_open();
	for (;;) {
		int running = ti_running();
		struct osd_item items[] = {
			{"Cartridge", cartridge_text(), OSD_ITEM_SUBMENU, M_CART},
			{"Disks", NULL, OSD_ITEM_SUBMENU, M_DISKS},
			{"Save State", NULL, OSD_ITEM_SUBMENU, M_SAVE},
			{"Load State", NULL, OSD_ITEM_SUBMENU, M_LOAD},
			{"Restart (switch the TI off and on)", NULL, 0, M_RESTART},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Machine", bmti994a_machine_text(), OSD_ITEM_SUBMENU, M_MACHINE},
			{"Joysticks", NULL, OSD_ITEM_SUBMENU, M_JOYSTICKS},
			{"Video", NULL, OSD_ITEM_SUBMENU, M_VIDEO},
			{"Sound", NULL, OSD_ITEM_SUBMENU, M_SOUND},
			{"Network", NULL, OSD_ITEM_SUBMENU, M_NETWORK},
			{"About", NULL, OSD_ITEM_SUBMENU, M_ABOUT},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Reboot", NULL, 0, M_REBOOT},
			{"Shut Down", NULL, 0, M_OFF},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{speed, NULL, OSD_ITEM_LABEL, -1},
		};
		int chosen, leave = FALSE;
		snprintf(speed, sizeof speed, "Running at %d%% of the TI's speed.",
		         bmti994a_speed_percent());
		chosen = osd_menu(title, items, sizeof(items) / sizeof(items[0]), &sel);

		if (!running && chosen >= M_CART && chosen <= M_RESTART) {
			osd_message("The TI isn't running: its console ROM isn't on the card.", TRUE);
			continue;
		}
		switch (chosen) {
		case M_CART: leave = cartridge_menu(); break;
		case M_DISKS: disks_menu(); break;
		case M_SAVE: states_menu(FALSE); leave = TRUE; break;
		case M_LOAD: leave = states_menu(TRUE); break;
		case M_RESTART: bmti994a_power_cycle(); leave = TRUE; break;
		case M_MACHINE: leave = machine_menu() && ti_running(); break;
		case M_JOYSTICKS: joysticks_menu(); break;
		case M_VIDEO: video_menu(); break;
		case M_SOUND: sound_menu(); break;
		case M_NETWORK: network_menu(); break;
		case M_ABOUT: about(); break;
		case M_REBOOT:
			if (osd_confirm("Reboot", "Reboot BMTI994A?"))
				power(0);
			break;
		case M_OFF:
			if (osd_confirm("Shut Down", "Shut down? It's then safe to switch off."))
				power(1);
			break;
		default:
			leave = TRUE;
			break;
		}
		if (leave || osd_closing() || bmti994a_pending_requests())
			break;
	}
	if (reboot_needed && !osd_closing())
		offer_reboot();
	osd_close();
}
