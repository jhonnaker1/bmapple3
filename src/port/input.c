/*
 * input.c - the keyboard, gamepads and joysticks into the TI, for
 * BMTI994A.
 *
 * Replaces ti99sim's SDL event loop (src/sdl/ti994a-sdl.cpp, Run()): once
 * a frame, the keys pressed since go to the TI's keyboard (keymap.cpp),
 * and its two joysticks are set from what each is set to (joy1= and
 * joy2=):
 *
 *   USB gamepad 1 or 2    the D-pad or left stick moves, A or B fires
 *   GPIO joystick 1 or 2  a joystick wired to the GPIO header
 *   the arrow keys        with Right Ctrl to fire
 *
 * A gamepad's other buttons are keys games ask for: X is Space, Y and
 * Start Enter, the shoulder buttons 1 and 2 (the number of players, in
 * many TI games), as ti99sim's front end makes a joystick's buttons digits.
 *
 * F12, the power key, a gamepad's Home button or Select and Start together
 * aren't the TI's: they ask for the menu (or to switch off), which the main
 * loop (platform.c) opens between frames.
 *
 * This file is part of BMTI994A, a bare metal TI-99/4A emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>
#include <string.h>

#include "../host.h"
#include "bmti994a.h"
#include "ti_machine.h"

/* Past a quarter of the range a stick counts as a direction. */
#define STICK_LOW  (32768 - 8192)
#define STICK_HIGH (32768 + 8192)

static const char *const source_names[JOY_SOURCES] = {
	"None", "USB Gamepad 1", "USB Gamepad 2", "GPIO Joystick 1", "GPIO Joystick 2",
	"Arrow Keys (Right Ctrl fires)"
};
static const char *const source_values[JOY_SOURCES] = {
	"none", "pad1", "pad2", "gpio1", "gpio2", "keys"
};

static int sources[2] = {-1, -1};

const char *bmti994a_joystick_source_name(int source)
{
	return source >= 0 && source < JOY_SOURCES ? source_names[source] : "";
}

int bmti994a_joystick_source(int n)
{
	if (n < 0 || n > 1)
		return JOY_NONE;
	if (sources[n] < 0) {
		const char *value = host_option(n ? "joy2" : "joy1", n ? "pad2" : "pad1");
		int s;
		sources[n] = n ? JOY_PAD2 : JOY_PAD1;
		for (s = 0; s < JOY_SOURCES; s++)
			if (strcmp(value, source_values[s]) == 0)
				sources[n] = s;
		bmti994a_set_arrow_joystick(bmti994a_joystick_source(0) == JOY_KEYS
		                            || bmti994a_joystick_source(1) == JOY_KEYS);
	}
	return sources[n];
}

void bmti994a_set_joystick_source(int n, int source)
{
	if (n < 0 || n > 1 || source < 0 || source >= JOY_SOURCES)
		return;
	sources[n] = source;
	bmti994a_save_setting(n ? "joy2" : "joy1", source_values[source]);
	bmti994a_set_arrow_joystick(bmti994a_joystick_source(0) == JOY_KEYS
	                            || bmti994a_joystick_source(1) == JOY_KEYS);
	ti_joystick(n, 0, 0, 0);
}

static int menu_requested;

static void keyboard(void)
{
	int usage, pressed;
	while (host_key_event(&usage, &pressed)) {
		/* The power key: Shut Down (the Pi 400 sends it for Fn+F10). */
		if (usage == USAGE_POWER) {
			if (pressed)
				bmti994a_request_power(1);
			continue;
		}
		if (usage == KEY_MENU) {
			if (pressed)
				menu_requested = TRUE;
			continue;
		}
		bmti994a_key(usage, pressed);
	}
}

/* Gamepad buttons that are keys, with a source key of their own each (not
   a USB usage: keymap.cpp's are below 0x100). */
static const struct {
	int bit;
	int sym;
	int vk;
} pad_keys[] = {
	{HOST_PAD_X, 0x100, 2 /* VK_SPACE */},
	{HOST_PAD_Y, 0x101, 1 /* VK_ENTER */},
	{HOST_PAD_START, 0x102, 1 /* VK_ENTER */},
	{HOST_PAD_L, 0x103, 13 /* VK_1 */},
	{HOST_PAD_R, 0x104, 14 /* VK_2 */},
};

static int pad_last_menu[HOST_PADS];
static int pad_last[HOST_PADS];

static void joystick(int n)
{
	int source = bmti994a_joystick_source(n), x = 0, y = 0, fire = 0;
	if (source == JOY_PAD1 || source == JOY_PAD2) {
		int pad = source - JOY_PAD1;
		int state = host_pad_state(pad), ax = host_pad_axis(pad, 0), ay = host_pad_axis(pad, 1);
		if (state < 0)
			state = 0;
		x = (state & HOST_PAD_LEFT) || (ax >= 0 && ax < STICK_LOW) ? -1
		    : (state & HOST_PAD_RIGHT) || ax > STICK_HIGH ? 1 : 0;
		y = (state & HOST_PAD_UP) || (ay >= 0 && ay < STICK_LOW) ? 1
		    : (state & HOST_PAD_DOWN) || ay > STICK_HIGH ? -1 : 0;
		fire = (state & (HOST_PAD_A | HOST_PAD_B)) != 0;
	} else if (source == JOY_GPIO1 || source == JOY_GPIO2) {
		int gpio = host_gpio_joystick(source - JOY_GPIO1);
		x = (gpio & HOST_JOY_LEFT) ? -1 : (gpio & HOST_JOY_RIGHT) ? 1 : 0;
		y = (gpio & HOST_JOY_UP) ? 1 : (gpio & HOST_JOY_DOWN) ? -1 : 0;
		fire = (gpio & HOST_JOY_FIRE) != 0;
	} else if (source == JOY_KEYS) {
		bmti994a_arrow_joystick(&x, &y, &fire);
	}
	ti_joystick(n, x, y, fire);
}

static void pads(void)
{
	int pad;
	for (pad = 0; pad < HOST_PADS; pad++) {
		int state = host_pad_state(pad), menu;
		unsigned k;
		if (state < 0)
			state = 0;
		menu = (state & HOST_PAD_HOME)
		       || ((state & HOST_PAD_SELECT) && (state & HOST_PAD_START));
		if (menu && !pad_last_menu[pad])
			menu_requested = TRUE;
		pad_last_menu[pad] = menu;
		if (menu)
			state &= ~(HOST_PAD_SELECT | HOST_PAD_START);
		for (k = 0; k < sizeof pad_keys / sizeof pad_keys[0]; k++) {
			int down = (state & pad_keys[k].bit) != 0;
			int sym = pad_keys[k].sym + pad * 8;
			if (down == ((pad_last[pad] & pad_keys[k].bit) != 0))
				continue;
			if (down)
				ti_keys_down(sym, pad_keys[k].vk, 0);
			else
				ti_key_up(sym);
		}
		pad_last[pad] = state;
	}
	joystick(0);
	joystick(1);
}

int bmti994a_read_input(void)
{
	int r;
	keyboard();
	pads();
	r = menu_requested;
	menu_requested = FALSE;
	return r;
}
