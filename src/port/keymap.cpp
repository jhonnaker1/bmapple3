/*
 * keymap.cpp - a PC keyboard as the TI-99/4A's, for BMTI994A.
 *
 * The TI's keyboard has 48 keys: the letters and digits, Space, Enter,
 * = / ; , . , Shift, Ctrl, Fctn and Alpha Lock. Everything else is typed
 * with Shift or Fctn: Fctn and a letter makes the symbols printed on the
 * front of the keys ([ is Fctn R, ' Fctn O, ? Fctn I...), Fctn and a
 * digit the editing keys (Fctn 1 deletes, Fctn 3 erases a line, Fctn 4 is
 * CLEAR, which stops a BASIC program, Fctn = QUIT), and Fctn E S D X move
 * the cursor. The keys on the TI matrix are ti99sim's virtual keys (VK_*);
 * as in ti99sim's SDL front end, each PC key presses one TI key, or two (a
 * symbol with Shift or Fctn), and when the TI's symbol is on a key without
 * Shift but the PC's Shift is held for it (" is Shift ' on a PC, Fctn P on
 * a TI), the TI doesn't see the Shift.
 *
 * A US layout PC keyboard:
 *
 *   letters, digits, Space, Enter    the same keys
 *   Shift, Ctrl                      Shift, Ctrl
 *   Alt, Windows/Command             Fctn
 *   Caps Lock                        Alpha Lock (it stays down until
 *                                    pressed again, as the TI's)
 *   symbols                          the TI's way of typing them
 *   arrow keys                       Fctn E S D X (the cursor)
 *   Backspace                        Fctn S (back a character)
 *   Delete, Insert                   Fctn 1 (DEL), Fctn 2 (INS)
 *   Esc                              Fctn 9 (BACK)
 *   Tab                              Fctn 7 (AID)
 *   F1 to F9                         Fctn 1 to Fctn 9
 *   F10                              Fctn = (QUIT)
 *   Home, Page Up, Page Down, End    Fctn 5 (BEGIN), 6 (PROC'D),
 *                                    4 (CLEAR), 8 (REDO)
 *   Pause                            Fctn 4 (CLEAR)
 *
 * When a TI joystick is set to the arrow keys (input.c), they move it
 * instead, and Right Ctrl fires.
 *
 * This file is part of BMTI994A, a bare metal TI-99/4A emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <cstdio>
#include <cstring>

#include "common.hpp"
#include "itms9901.hpp"

#include "../host.h"
#include "bmti994a.h"
#include "osd.h"
#include "ti_machine.h"

/* The source key for Alpha Lock while it's down: not a USB usage. */
static constexpr int SYM_ALPHA_LOCK = 0x1ff;

namespace {

struct ti_keys {
	VIRTUAL_KEY_E vk1, vk2;
	bool hide_shift;          /* the PC's Shift isn't the TI's */
};

struct key_map {
	int usage;
	ti_keys normal, shifted;
};

constexpr ti_keys K(VIRTUAL_KEY_E a, VIRTUAL_KEY_E b = VK_NONE, bool hide = false)
{
	return ti_keys{a, b, hide};
}

/* Keys whose TI keys are other with the PC's Shift. Letters and digits
   are the same keys with or without it. */
const key_map symbols[] = {
	{0x2d, K(VK_SHIFT, VK_DIVIDE), K(VK_FCTN, VK_U, true)},      /* - _ */
	{0x2e, K(VK_EQUALS), K(VK_EQUALS)},                           /* = + */
	{0x2f, K(VK_FCTN, VK_R), K(VK_FCTN, VK_F, true)},             /* [ { */
	{0x30, K(VK_FCTN, VK_T), K(VK_FCTN, VK_G, true)},             /* ] } */
	{0x31, K(VK_FCTN, VK_Z), K(VK_FCTN, VK_A, true)},             /* \ | */
	{0x32, K(VK_FCTN, VK_Z), K(VK_FCTN, VK_A, true)},             /* (non-US \ |) */
	{0x33, K(VK_SEMICOLON), K(VK_SEMICOLON)},                     /* ; : */
	{0x34, K(VK_FCTN, VK_O), K(VK_FCTN, VK_P, true)},             /* ' " */
	{0x35, K(VK_FCTN, VK_C), K(VK_FCTN, VK_W, true)},             /* ` ~ */
	{0x36, K(VK_COMMA), K(VK_COMMA)},                             /* , < */
	{0x37, K(VK_PERIOD), K(VK_PERIOD)},                           /* . > */
	{0x38, K(VK_DIVIDE), K(VK_FCTN, VK_I, true)},                 /* / ? */
	{0x64, K(VK_FCTN, VK_Z), K(VK_FCTN, VK_A, true)},             /* (non-US \ |) */
	/* The keypad. */
	{0x54, K(VK_DIVIDE, VK_NONE, true), K(VK_DIVIDE, VK_NONE, true)},
	{0x55, K(VK_SHIFT, VK_8), K(VK_SHIFT, VK_8)},
	{0x56, K(VK_SHIFT, VK_DIVIDE), K(VK_SHIFT, VK_DIVIDE)},
	{0x57, K(VK_SHIFT, VK_EQUALS), K(VK_SHIFT, VK_EQUALS)},
	{0x63, K(VK_PERIOD, VK_NONE, true), K(VK_PERIOD, VK_NONE, true)},
	/* Editing keys: Fctn and a digit, or the cursor. */
	{USAGE_RETURN, K(VK_ENTER), K(VK_ENTER)},
	{USAGE_KP_ENTER, K(VK_ENTER), K(VK_ENTER)},
	{USAGE_SPACE, K(VK_SPACE), K(VK_SPACE)},
	{USAGE_ESCAPE, K(VK_FCTN, VK_9), K(VK_FCTN, VK_9)},
	{USAGE_BACKSPACE, K(VK_FCTN, VK_S), K(VK_FCTN, VK_S)},
	{USAGE_TAB, K(VK_FCTN, VK_7), K(VK_FCTN, VK_7)},
	{USAGE_DELETE, K(VK_FCTN, VK_1), K(VK_FCTN, VK_1)},
	{USAGE_INSERT, K(VK_FCTN, VK_2), K(VK_FCTN, VK_2)},
	{USAGE_HOME, K(VK_FCTN, VK_5), K(VK_FCTN, VK_5)},
	{USAGE_PAGEUP, K(VK_FCTN, VK_6), K(VK_FCTN, VK_6)},
	{USAGE_PAGEDOWN, K(VK_FCTN, VK_4), K(VK_FCTN, VK_4)},
	{USAGE_END, K(VK_FCTN, VK_8), K(VK_FCTN, VK_8)},
	{USAGE_PAUSE, K(VK_FCTN, VK_4), K(VK_FCTN, VK_4)},
	{USAGE_UP, K(VK_FCTN, VK_E), K(VK_FCTN, VK_E)},
	{USAGE_DOWN, K(VK_FCTN, VK_X), K(VK_FCTN, VK_X)},
	{USAGE_LEFT, K(VK_FCTN, VK_S), K(VK_FCTN, VK_S)},
	{USAGE_RIGHT, K(VK_FCTN, VK_D), K(VK_FCTN, VK_D)},
	{USAGE_F10, K(VK_FCTN, VK_EQUALS), K(VK_FCTN, VK_EQUALS)},
	/* The modifiers. */
	{USAGE_LSHIFT, K(VK_SHIFT), K(VK_SHIFT)},
	{USAGE_RSHIFT, K(VK_SHIFT), K(VK_SHIFT)},
	{USAGE_LCTRL, K(VK_CTRL), K(VK_CTRL)},
	{USAGE_RCTRL, K(VK_CTRL), K(VK_CTRL)},
	{USAGE_LALT, K(VK_FCTN), K(VK_FCTN)},
	{USAGE_RALT, K(VK_FCTN), K(VK_FCTN)},
	{USAGE_LGUI, K(VK_FCTN), K(VK_FCTN)},
	{USAGE_RGUI, K(VK_FCTN), K(VK_FCTN)},
};

bool alpha_lock = true;
bool alpha_lock_read = false;
bool arrow_joystick = false;
int arrows;                   /* bits: up, down, left, right, fire */
bool shift_hidden[256];
bool held[256];

bool pc_shift()
{
	return (host_key_modifiers() & 0x22) != 0;
}

bool lookup(int usage, ti_keys &keys)
{
	bool shift = pc_shift();
	if (usage >= 0x04 && usage <= 0x1d) {
		keys = K((VIRTUAL_KEY_E) (VK_A + usage - 0x04));
		return true;
	}
	if (usage >= 0x1e && usage <= 0x27) {
		/* 1-9, 0: the TI's Shift and a digit is the PC's symbol. */
		keys = K((VIRTUAL_KEY_E) (usage == 0x27 ? VK_0 : VK_1 + usage - 0x1e));
		return true;
	}
	if (usage >= 0x59 && usage <= 0x62) {
		/* The keypad's digits, whatever the Shift. */
		keys = K((VIRTUAL_KEY_E) (usage == 0x62 ? VK_0 : VK_1 + usage - 0x59), VK_NONE, true);
		return true;
	}
	if (usage >= USAGE_F1 && usage < USAGE_F10) {
		keys = K(VK_FCTN, (VIRTUAL_KEY_E) (VK_1 + usage - USAGE_F1));
		return true;
	}
	for (const auto &m : symbols) {
		if (m.usage == usage) {
			keys = shift ? m.shifted : m.normal;
			return true;
		}
	}
	return false;
}

void set_arrow(int bit, bool down)
{
	if (down)
		arrows |= bit;
	else
		arrows &= ~bit;
}

bool arrow_key(int usage, int pressed)
{
	switch (usage) {
	case USAGE_UP: set_arrow(1, pressed); return true;
	case USAGE_DOWN: set_arrow(2, pressed); return true;
	case USAGE_LEFT: set_arrow(4, pressed); return true;
	case USAGE_RIGHT: set_arrow(8, pressed); return true;
	case USAGE_RCTRL: set_arrow(16, pressed); return true;
	default: return false;
	}
}

}  // namespace

extern "C" int bmti994a_alpha_lock(void)
{
	if (!alpha_lock_read) {
		alpha_lock = bmti994a_setting_on("alpha_lock", TRUE);
		alpha_lock_read = true;
	}
	return alpha_lock;
}

/* Alpha Lock down (it locks) or up. The TI starts with it as last set. */
extern "C" void bmti994a_set_alpha_lock(int on)
{
	alpha_lock = on != 0;
	alpha_lock_read = true;
	ti_key_up(SYM_ALPHA_LOCK);
	if (alpha_lock)
		ti_keys_down(SYM_ALPHA_LOCK, VK_CAPSLOCK, VK_NONE);
}

extern "C" void bmti994a_set_arrow_joystick(int on)
{
	arrow_joystick = on != 0;
	arrows = 0;
}

extern "C" void bmti994a_arrow_joystick(int *x, int *y, int *fire)
{
	*x = (arrows & 8) ? 1 : (arrows & 4) ? -1 : 0;
	*y = (arrows & 1) ? 1 : (arrows & 2) ? -1 : 0;
	*fire = (arrows & 16) != 0;
}

extern "C" void bmti994a_key(int usage, int pressed)
{
	ti_keys keys;
	if (usage < 0 || usage > 0xff)
		return;
	if (usage == USAGE_CAPS_LOCK) {
		if (pressed) {
			bmti994a_set_alpha_lock(!alpha_lock);
			bmti994a_save_setting("alpha_lock", alpha_lock ? "1" : "0");
			osd_notify(alpha_lock ? "Alpha Lock down" : "Alpha Lock up");
		}
		return;
	}
	if (arrow_joystick && arrow_key(usage, pressed))
		return;
	if (!pressed) {
		if (!held[usage])
			return;
		held[usage] = false;
		ti_key_up(usage);
		if (shift_hidden[usage]) {
			shift_hidden[usage] = false;
			ti_hide_shift(FALSE);
		}
		return;
	}
	if (held[usage] || !lookup(usage, keys))
		return;
	held[usage] = true;
	if (keys.hide_shift && pc_shift()) {
		shift_hidden[usage] = true;
		ti_hide_shift(TRUE);
	}
	ti_keys_down(usage, keys.vk1, keys.vk2);
}

extern "C" void bmti994a_release_keys(void)
{
	for (int usage = 0; usage < 256; usage++)
		if (held[usage])
			bmti994a_key(usage, 0);
	arrows = 0;
}
