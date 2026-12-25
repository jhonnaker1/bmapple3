/*
 * input.c - the keyboard and joysticks into the Apple III, for BMApple3.
 *
 * The Apple III's keyboard is an AY-3600 scanning a matrix; each key the
 * PC keyboard presses is put at its place there (a3_key(), MAME's layout),
 * where the Apple III keyboard has it, an American keyboard's: the keys
 * the Apple III lacks go nowhere. The modifiers: Shift, Control, Caps Lock
 * as ALPHA LOCK (a locking key, as on the Apple III: on to start with),
 * the left Alt or Windows key as Open Apple and the right ones as Solid
 * Apple. F11 is the Apple III's RESET key, Ctrl-F11 CTRL-RESET. F10
 * shows the Grafex-32 card's screen in place of the Apple III's, or back.
 *
 * F12 and the power key, a gamepad's Home button or Select and Start
 * together are BMApple3's: they ask for its menu (or to switch off).
 *
 * The joysticks: the Apple III's analog joysticks 1 and 2 (and their buttons)
 * both come from one USB gamepad's left stick or d-pad, or a GPIO joystick
 * (joystick=): A and B are its buttons.
 *
 * This file is part of BMApple3, a bare metal Apple III emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>
#include <string.h>

#include "../host.h"
#include "a3core.h"
#include "bmapple3.h"
#include "profiles.h"
#include "screen_capture.h"

static const char *const source_names[JOY_SOURCES] = {
	"None", "USB Gamepad 1", "USB Gamepad 2", "GPIO Joystick 1", "GPIO Joystick 2"
};
static const char *const source_values[JOY_SOURCES] = {
	"none", "pad1", "pad2", "gpio1", "gpio2"
};

static int source = -1;

const char *bmapple3_joystick_source_name(int s)
{
	return s >= 0 && s < JOY_SOURCES ? source_names[s] : "";
}

int bmapple3_joystick_source(void)
{
	if (source < 0) {
		const char *value = bmapple3_option("joystick", "pad1");
		int s;
		source = JOY_PAD1;
		for (s = 0; s < JOY_SOURCES; s++)
			if (strcmp(value, source_values[s]) == 0)
				source = s;
	}
	return source;
}

void bmapple3_set_joystick_source(int s)
{
	if (s < 0 || s >= JOY_SOURCES)
		return;
	source = s;
	bmapple3_save_setting("joystick", source_values[s]);
}

/* ---- Keyboard ---------------------------------------------------------------- */

/* USB HID usage -> the AY-3600 matrix (x * 10 + y), -1 for none. */
static signed char usage_to_matrix[256];

static void make_key_map(void)
{
	/* the matrix codes of a to z */
	static const signed char letter_codes[26] = {
		20, 34, 32, 22, 13, 23, 25, 24, 18, 26, 27, 29, 36,
		35, 19, 58, 11, 14, 21, 15, 17, 33, 12, 31, 16, 30
	};
	static const struct { int usage, code; } others[] = {
		{0x1e, 1}, {0x1f, 2}, {0x20, 3}, {0x21, 4}, {0x22, 5}, {0x23, 6}, {0x24, 7},
		{0x25, 8}, {0x26, 9}, {0x27, 48},
		{0x28, 66}, {0x29, 0}, {0x2a, 68}, {0x2b, 10}, {0x2c, 73}, {0x2d, 49}, {0x2e, 47},
		{0x2f, 59}, {0x30, 57}, {0x31, 46}, {0x33, 28}, {0x34, 69}, {0x35, 56},
		{0x36, 37}, {0x37, 38}, {0x38, 39}, {0x4c, 68},
		{USAGE_RIGHT, 76}, {USAGE_LEFT, 78}, {USAGE_DOWN, 77}, {USAGE_UP, 67},
		{0x56, 75}, {USAGE_KP_ENTER, 72},
		{0x59, 65}, {0x5a, 63}, {0x5b, 61}, {0x5c, 55}, {0x5d, 53}, {0x5e, 51},
		{0x5f, 45}, {0x60, 43}, {0x61, 41}, {0x62, 64}, {0x63, 62},
	};
	unsigned i;
	memset(usage_to_matrix, -1, sizeof usage_to_matrix);
	for (i = 0; i < 26; i++)
		usage_to_matrix[USAGE_A + i] = letter_codes[i];
	for (i = 0; i < sizeof others / sizeof others[0]; i++)
		usage_to_matrix[others[i].usage] = (signed char) others[i].code;
}

static int menu_requested;
static unsigned char held[256];
static int alpha_lock = TRUE;

static int modifiers(void)
{
	int m = 0;
	if (held[USAGE_LSHIFT]) m |= A3_MOD_LSHIFT;
	if (held[USAGE_RSHIFT]) m |= A3_MOD_RSHIFT;
	if (held[USAGE_LCTRL] || held[USAGE_RCTRL]) m |= A3_MOD_CTRL;
	if (held[USAGE_LALT] || held[USAGE_LGUI]) m |= A3_MOD_OPEN_APPLE;
	if (held[USAGE_RALT] || held[USAGE_RGUI]) m |= A3_MOD_SOLID_APPLE;
	if (alpha_lock) m |= A3_MOD_CAPS;
	return m;
}

int bmapple3_alpha_lock(void)
{
	return alpha_lock;
}

void bmapple3_set_alpha_lock(int on)
{
	alpha_lock = on != 0;
	a3_set_modifiers(modifiers());
}

static void keyboard(void)
{
	int usage, pressed;
	static int map_made;
	if (!map_made) {
		make_key_map();
		map_made = TRUE;
		a3_set_modifiers(modifiers());
	}
	while (host_key_event(&usage, &pressed)) {
		if (usage < 0 || usage > 255)
			continue;
		/* The power key: Shut Down (the Pi 400 sends it for Fn+F10). */
		if (usage == USAGE_POWER) {
			if (pressed)
				bmapple3_request_power(1);
			continue;
		}
		if (usage == KEY_MENU) {
			if (pressed && (host_key_modifiers() & 0x22))   /* a Shift key */
				bmapple3_capture_key();
			else if (pressed)
				menu_requested = TRUE;
			continue;
		}
		if (usage == USAGE_CAPS_LOCK) {
			if (pressed)
				alpha_lock = !alpha_lock;
			a3_set_modifiers(modifiers());
			continue;
		}
		if (usage == USAGE_F10) {
			if (pressed)
				bmapple3_toggle_grafex();
			continue;
		}
		if (usage == KEY_RESET) {
			if (pressed)
				a3_reset_key(held[USAGE_LCTRL] || held[USAGE_RCTRL]);
			continue;
		}
		if (pressed == held[usage] && !pressed)
			continue;
		held[usage] = (unsigned char) (pressed != 0);
		a3_set_modifiers(modifiers());
		if (usage < USAGE_LCTRL && usage_to_matrix[usage] >= 0)
			a3_key(usage_to_matrix[usage], pressed);
	}
}

void bmapple3_release_keys(void)
{
	int u;
	for (u = 0; u < 256; u++)
		if (held[u]) {
			held[u] = 0;
			if (u < USAGE_LCTRL && usage_to_matrix[u] >= 0)
				a3_key(usage_to_matrix[u], 0);
		}
	a3_set_modifiers(modifiers());
}

/* ---- Joysticks --------------------------------------------------------------- */

static int pad_last_menu[HOST_PADS];

static void joystick(void)
{
	int s = bmapple3_joystick_source(), x = 128, y = 128, buttons = 0;
	if (s == JOY_PAD1 || s == JOY_PAD2) {
		int pad = s - JOY_PAD1;
		int state = host_pad_state(pad), ax = host_pad_axis(pad, 0), ay = host_pad_axis(pad, 1);
		if (state < 0)
			state = 0;
		if (ax >= 0) x = ax >> 8;
		if (ay >= 0) y = ay >> 8;
		if (state & HOST_PAD_LEFT) x = 0;
		if (state & HOST_PAD_RIGHT) x = 255;
		if (state & HOST_PAD_UP) y = 0;
		if (state & HOST_PAD_DOWN) y = 255;
		if (state & HOST_PAD_A) buttons |= 1;
		if (state & HOST_PAD_B) buttons |= 2;
	} else if (s == JOY_GPIO1 || s == JOY_GPIO2) {
		int gpio = host_gpio_joystick(s - JOY_GPIO1);
		if (gpio & HOST_JOY_LEFT) x = 0;
		if (gpio & HOST_JOY_RIGHT) x = 255;
		if (gpio & HOST_JOY_UP) y = 0;
		if (gpio & HOST_JOY_DOWN) y = 255;
		if (gpio & HOST_JOY_FIRE) buttons |= 1;
	}
	/* the same joystick in both ports: programs read port A or port B
	   (Sandman: A), and hardly any uses two */
	a3_joystick(0, x, y, buttons);
	a3_joystick(1, x, y, buttons);
}

static void pads(void)
{
	int pad;
	for (pad = 0; pad < HOST_PADS; pad++) {
		int state = host_pad_state(pad), menu;
		if (state < 0)
			state = 0;
		menu = (state & HOST_PAD_HOME)
		       || ((state & HOST_PAD_SELECT) && (state & HOST_PAD_START));
		if (menu && !pad_last_menu[pad])
			menu_requested = TRUE;
		pad_last_menu[pad] = menu;
	}
	joystick();
}

/* A USB mouse, for the Apple II Mouse Card */
static void mouse(void)
{
	int dx, dy, buttons;
	if (host_mouse_read(&dx, &dy, &buttons))
		a3_mouse(dx, dy, buttons & 1);
}

int bmapple3_read_input(void)
{
	int r;
	keyboard();
	pads();
	mouse();
	r = menu_requested;
	menu_requested = FALSE;
	return r;
}
