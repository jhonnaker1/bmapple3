/*
 * BMApple3 - the Apple III machine: memory, I/O, keyboard, clock, video.
 *
 * Ported from MAME's Apple /// driver (src/mame/apple/apple3.cpp,
 * apple3_m.cpp, apple3_v.cpp, apple3.h):
 *
 *   license: BSD-3-Clause
 *   copyright-holders: Nathan Woods, R. Belmont
 *
 *   Special thanks to Chris Smolinski (author of the Sara emulator) for his
 *   input about this poorly known system. Also thanks to Washington Apple Pi
 *   for the "Apple III DVD" containing the technical manual, schematics, and
 *   software.
 *
 * The MAME device framework (timers, address maps, slot cards, screen
 * partial updates) is replaced by a loop that runs the CPU and steps the
 * chips by elapsed time. BMApple3's changes and additions:
 *
 * Copyright (C) 2026 jhonnaker1. GNU General Public License version 3 or later.
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

#include "a3core.h"
#include "a3_cpu.h"
#include "a3disk.h"
#include "via6522.h"
#include "a3card.h"
#include "a3acia.h"
#include "a3state.h"

/* ------------------------------------------------------------------ state */

#define VAR_VM0 0x0001
#define VAR_VM1 0x0002
#define VAR_VM2 0x0004
#define VAR_VM3 0x0008

#define ENV_SLOWSPEED   0x80
#define ENV_IOENABLE    0x40
#define ENV_VIDENABLE   0x20
#define ENV_NMIENABLE   0x10
#define ENV_WRITEPROT   0x08
#define ENV_STACK1XX    0x04
#define ENV_PRIMARYROM  0x02
#define ENV_ROMENABLE   0x01

static constexpr uint32_t UNITS_PER_VIA_TICK = a3time::UNITS_PER_SLOW_CYCLE;
static constexpr uint32_t VBL_START = 192 * a3time::UNITS_PER_LINE;

namespace {

struct Apple3 {
    NClock clock;
    cpu_state cpu;
    MMU mmu;
    BaseCPU *core = nullptr;

    uint8_t rom[0x1000];
    uint8_t *ram = nullptr;
    uint32_t ram_size = 0;
    uint32_t next_ram_size = 256 * 1024;

    Via6522 via[2];
    A3Disk disk;

    uint32_t flags = 0;
    uint8_t via_0_a = 0xff, via_0_b = 0, via_1_a = 0xff, via_1_b = 0;
    uint32_t zpa = 0;
    bool sync = false;
    uint8_t indir_bank = 0;
    uint8_t char_mem[0x800];
    uint32_t hgr_map[192];

    uint8_t *bank2, *bank3, *bank4, *bank5, *bank6, *bank7rd, *bank7wr;
    uint8_t *bank8, *bank9, *bank10, *bank11;

    /* interrupts */
    bool irq_line = false;
    bool acia_irq = false;
    bool reset_latch = false, nmi_latch = false;

    /* keyboard */
    int mods = 0;
    uint8_t keys_down[80];
    int last_b = -1;
    uint8_t transchar = 0;
    uint8_t strobe = 0;
    bool anykeydown = false;
    uint64_t repeat_at = 0;

    /* sound */
    int bell_state = 0;
    int c040_time = 0;
    uint64_t c040_next = 0;
    int audio_hz = 48000;
    uint64_t audio_last = 0;
    uint64_t audio_acc_units = 0;
    int64_t audio_acc_level = 0;
    int32_t dc = 0;
    int16_t audio_buf[16384];
    int audio_head = 0, audio_tail = 0;

    /* video */
    bool charwrt = false;
    int smoothscr = 0, va = 0, vb = 0, vc = 0;
    bool in_vblank = false;
    uint8_t screen[A3_SCREEN_W * A3_SCREEN_H];
    uint32_t palette[32];

    /* paddles */
    int analog_sel = 0;
    bool ramp_active = false;
    bool pdl_running = false;
    int pdl_charge = 0;
    uint64_t pdl_last = 0;
    uint8_t joy[4] = {0x80, 0x80, 0x80, 0x80};
    uint8_t joybuttons = 0;
    /* the mouse (for the Mouse Card): where it has moved to */
    int mouse_x = 0, mouse_y = 0;
    bool mouse_button = false;

    /* clock chip: its registers, and for its interrupts a millisecond count
       (as MAME's, 0-998), when the next is due, the counters at the last
       second and the comparator's last result */
    uint8_t rtc_regs[0x18];
    int rtc_ms = 0;
    uint64_t rtc_next = 0;
    uint8_t rtc_prev[8];
    bool rtc_cmp = false;

    /* the serial port */
    A3Acia acia;

    /* slots 1-4, and the card whose C800-CFFF space is in (-1: none) */
    A3Card *slots[5] = {nullptr, nullptr, nullptr, nullptr, nullptr};
    int cnxx_slot = -1;
    uint8_t inh_mask = 0;    /* slots whose cards take addresses over (/INH) */
    uint8_t dma_mask = 0;    /* slots whose cards hold the bus (DMA) */
    uint8_t irq_mask = 0;    /* slots whose cards want an interrupt */

    uint64_t via_last = 0;
    uint64_t pb6_line = 0;   /* the last line whose start was seen (from time 0) */
    int render_y = 0;        /* the screen is drawn down to here this frame */
    bool trace = false;
};

Apple3 m;

} // namespace

void (*a3_get_time)(int *, int *, int *, int *, int *, int *, int *) = nullptr;

/* ---------------------------------------------------------------- palette */

static const unsigned char apple3_palette[] = {
    /* text colors, which don't match the Apple II palette */
    0x0, 0x0, 0x0,  0x5, 0x0, 0x5,  0x0, 0x0, 0x9,  0xD, 0x2, 0xD,
    0x0, 0x7, 0x2,  0xa, 0xa, 0xa,  0x2, 0x2, 0xF,  0x6, 0xA, 0xF,
    0x8, 0x5, 0x0,  0xF, 0x6, 0x0,  0x5, 0x5, 0x5,  0xF, 0x9, 0xF,
    0x1, 0xD, 0x0,  0xe, 0xe, 0x0,  0x4, 0xe, 0xd,  0xF, 0xF, 0xF,
    /* graphics colors, which *are* Apple II order */
    0x0, 0x0, 0x0,  0xD, 0x0, 0x3,  0x0, 0x0, 0x9,  0xD, 0x2, 0xD,
    0x0, 0x7, 0x2,  0x5, 0x5, 0x5,  0x2, 0x2, 0xF,  0x6, 0xA, 0xF,
    0x8, 0x5, 0x0,  0xF, 0x6, 0x0,  0xA, 0xA, 0xA,  0xF, 0x9, 0x8,
    0x1, 0xD, 0x0,  0xF, 0xF, 0x0,  0x4, 0xF, 0x9,  0xF, 0xF, 0xF
};

enum { BLACK = 0, GREEN = 12, WHITE = 15 };

static const uint32_t text_map[] = {
    0x400, 0x480, 0x500, 0x580, 0x600, 0x680, 0x700, 0x780,
    0x428, 0x4a8, 0x528, 0x5a8, 0x628, 0x6a8, 0x728, 0x7a8,
    0x450, 0x4d0, 0x550, 0x5d0, 0x650, 0x6d0, 0x750, 0x7d0
};

/* ----------------------------------------------------------------- memory */

static uint8_t *bankaddr(uint16_t bank, uint32_t offset)
{
    if (bank != (uint16_t)~0) {
        bank %= m.ram_size / 0x8000;
        if ((bank + 1u) == (m.ram_size / 0x8000))
            bank = 0x02;
    }
    offset += ((uint32_t)bank) * 0x8000;
    offset %= m.ram_size;
    return &m.ram[offset];
}

static uint8_t *get_zpa_addr(uint32_t offset)
{
    m.zpa = (((uint32_t)m.via_0_b) * 0x100) + offset;
    if (m.via_0_b < 0x20)
        return bankaddr(~0, m.zpa);
    else if (m.via_0_b > 0x9F)
        return bankaddr(~0, m.zpa - 0x8000);
    else
        return bankaddr(m.via_1_a, m.zpa - 0x2000);
}

static void update_memory()
{
    uint16_t bank;
    uint8_t page;

    m.clock.slow = (m.via_0_a & ENV_SLOWSPEED) != 0;
    m.clock.video = (m.via_0_a & ENV_VIDENABLE) != 0;

    if (!(m.via_0_a & ENV_STACK1XX)) {
        if (m.via_0_b < 0x20) {
            bank = ~0;
            page = m.via_0_b ^ 0x01;
        } else if (m.via_0_b >= 0xA0) {
            bank = ~0;
            page = (m.via_0_b ^ 0x01) - 0x80;
        } else {
            bank = m.via_1_a;
            page = (m.via_0_b ^ 0x01) - 0x20;
        }
    } else {
        bank = ~0;
        page = 0x01;
    }
    m.bank2 = bankaddr(bank, ((uint32_t)page) * 0x100);
    m.bank3 = bankaddr(~0, 0x0200);
    m.bank4 = bankaddr(m.via_1_a, 0x0000);
    m.bank5 = bankaddr(~0, 0x2000);
    if (!(m.via_0_a & ENV_IOENABLE)) {
        m.bank8 = bankaddr(~0, 0x4000);
        m.bank9 = bankaddr(~0, 0x4100);
        m.bank11 = bankaddr(~0, 0x4800);
    }
    m.bank10 = bankaddr(~0, 0x4500);
    m.bank6 = bankaddr(~0, 0x5000);
    m.bank7wr = bankaddr(~0, 0x7000);
    m.bank7rd = (m.via_0_a & ENV_ROMENABLE) ? m.rom : m.bank7wr;
}

static uint8_t *get_indexed_addr(uint32_t offset)
{
    if (m.indir_bank == 0x8f) {
        /* get at that special ram under the VIAs */
        if (offset >= 0xFFD0 && offset <= 0xFFEF)
            return bankaddr(~0, offset & 0x7FFF);
        else if (offset < 0x2000)
            return bankaddr(~0, offset);
        else if (offset > 0x9FFF)
            return bankaddr(~0, offset - 0x8000);
        else
            return &m.ram[offset - 0x2000];
    }
    return bankaddr(m.indir_bank, offset);
}

/* ---------------------------------------------------------------- devices */

static uint64_t disk_now() { return m.clock.time / a3time::UNITS_PER_SLOW_CYCLE; }

static void update_irq()
{
    bool irq = m.via[0].irq() || m.via[1].irq() || m.acia_irq;
    m.irq_line = irq;
    m.cpu.irq_asserted = irq;
}

static void via_irq(void *, bool) { update_irq(); }

static void via_out(uint8_t *var, uint8_t data)
{
    if (*var != data) {
        *var = data;
        update_memory();
    }
}

static void via0_out_a(void *, uint8_t d) { via_out(&m.via_0_a, d); }
static void via0_out_b(void *, uint8_t d) { via_out(&m.via_0_b, d); }
static void via1_out_a(void *, uint8_t d) { via_out(&m.via_1_a, d); }

static void audio_advance();
static void via1_out_b(void *, uint8_t d)
{
    audio_advance();
    via_out(&m.via_1_b, d);
}

static uint8_t via1_in_a(void *)
{
    /* PA7: IRQ status, active low. PA4/PA5: slot 4's and slot 3's IRQs,
       active low (MAME's a2bus_irq_w) */
    uint8_t v = m.irq_line ? 0x7f : 0xff;
    if (m.irq_mask & (1 << 4)) v &= ~0x10;
    if (m.irq_mask & (1 << 3)) v &= ~0x20;
    return v;
}

static uint8_t via1_in_b(void *)
{
    /* PB6: low while the beam draws a visible line */
    uint32_t pos = m.clock.frame_pos;
    uint32_t line = pos / a3time::UNITS_PER_LINE;
    bool active = line < 192 && (pos - line * a3time::UNITS_PER_LINE) < a3time::UNITS_ACTIVE;
    return active ? 0xbf : 0xff;
}

static void bell_toggle()
{
    audio_advance();
    m.bell_state ^= 1;
}

/* -------------------------------------------------------------- MM58167 */

static uint8_t bcd(int v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }

/* The counters (registers 0-7) from the host's time; the thousandths and
   hundredths from the Apple III's. */
static void rtc_counters()
{
    int y, mo, md, wd, h, mi, s;
    if (a3_get_time) {
        a3_get_time(&y, &mo, &md, &wd, &h, &mi, &s);
    } else {
        time_t t = time(nullptr);
        struct tm *tm = localtime(&t);
        y = tm->tm_year + 1900; mo = tm->tm_mon + 1; md = tm->tm_mday;
        wd = tm->tm_wday; h = tm->tm_hour; mi = tm->tm_min; s = tm->tm_sec;
    }
    uint64_t us = a3_time_us();
    m.rtc_regs[0] = bcd((us / 1000) % 10) << 4;
    m.rtc_regs[1] = bcd((us / 10000) % 100);
    m.rtc_regs[2] = bcd(s);
    m.rtc_regs[3] = bcd(mi);
    m.rtc_regs[4] = bcd(h);
    m.rtc_regs[5] = bcd(wd + 1);
    m.rtc_regs[6] = bcd(md);
    m.rtc_regs[7] = bcd(mo);
    (void)y;
}

/* The interrupt: a bit in the status register (0x10), and the line to the
   second 6522's CA1 (MAME: m_rtc->irq() to m_via[1]->write_ca1) until the
   status is read. */
static void rtc_set_irq(int bit)
{
    m.rtc_regs[0x10] |= (uint8_t)(1 << bit);
    m.via[1].write_ca1(true);
}

/* A thousandth of a second (after MAME's mm58167_device::clock_tick): the
   enabled interrupts (control register 0x11) of the second, minute, hour,
   day, week and month changing, every tenth of a second, and the
   comparator (registers 8-15 against the counters). */
static void rtc_tick()
{
    uint8_t ctl = m.rtc_regs[0x11];
    if (++m.rtc_ms >= 999) m.rtc_ms = 0;
    /* the counters are the host's (MAME counts its own and looks every
       999 ms): looked at each thousandth, so a change is seen as it
       happens */
    if (ctl & 0xfc) {
        rtc_counters();
        const uint8_t *now = m.rtc_regs, *old = m.rtc_prev;
        if ((ctl & 0x04) && now[2] != old[2]) rtc_set_irq(2);
        if ((ctl & 0x08) && now[3] != old[3]) rtc_set_irq(3);
        if ((ctl & 0x10) && now[4] != old[4]) rtc_set_irq(4);
        if ((ctl & 0x20) && now[6] != old[6]) rtc_set_irq(5);
        if ((ctl & 0x40) && now[5] < old[5]) rtc_set_irq(6);
        if ((ctl & 0x80) && now[7] != old[7]) rtc_set_irq(7);
        memcpy(m.rtc_prev, m.rtc_regs, sizeof m.rtc_prev);
    }
    if ((ctl & 0x02) && (m.rtc_ms % 100) == 0)
        rtc_set_irq(1);
    if (ctl & 0x01) {
        rtc_counters();
        bool match = true;
        for (int i = 0; i <= 7 && match; i++) {
            uint8_t c = m.rtc_regs[i + 8], v = m.rtc_regs[i];
            /* a nibble with its two high bits set always matches; the
               thousandths use only the high nibble, the day of the week
               only the low one */
            if (i != 0 && (c & 0x0c) != 0x0c && (c & 0x0f) != (v & 0x0f)) match = false;
            if (i != 5 && (c & 0xc0) != 0xc0 && (c & 0xf0) != (v & 0xf0)) match = false;
        }
        if (match && !m.rtc_cmp) rtc_set_irq(0);
        m.rtc_cmp = match;
    }
}

static uint8_t rtc_read(uint8_t reg)
{
    reg &= 0x1f;
    if (reg >= 0x18) return 0xff;
    if (reg <= 7) rtc_counters();
    if (reg == 0x10) {
        /* reading the status clears it, and the interrupt */
        uint8_t v = m.rtc_regs[reg];
        m.rtc_regs[reg] = 0;
        m.via[1].write_ca1(false);
        return v;
    }
    return m.rtc_regs[reg];
}

static void rtc_write(uint8_t reg, uint8_t data)
{
    reg &= 0x1f;
    if (reg >= 0x18) return;
    if (reg >= 0x08 && reg != 0x10) m.rtc_regs[reg] = data;
    if (reg == 0x11) {
        /* the counters as interrupts are turned on, so the first second
           isn't taken for a change */
        rtc_counters();
        memcpy(m.rtc_prev, m.rtc_regs, sizeof m.rtc_prev);
    }
    if (reg == 0x13 && data == 0xff)
        for (int i = 8; i < 0x10; i++) m.rtc_regs[i] = 0;
    if (reg == 0x15) m.rtc_ms = 0;   /* GO: the thousandths start again */
}

/* -------------------------------------------------------------- keyboard */

/* MAME apple3_m.cpp: the AY-3600 code (matrix x*10+y) -> ASCII, per
   normal / shift / control / both */
static const uint8_t key_remap[0x50][4] = {
    { 0x9b,0x9b,0x9b,0x9b }, { 0x31,0x21,0x31,0x31 }, { 0x32,0x40,0x32,0x00 }, { 0x33,0x23,0x33,0x23 },
    { 0x34,0x24,0x34,0x24 }, { 0x35,0x25,0x35,0x25 }, { 0x36,0x5e,0x35,0x53 }, { 0x37,0x26,0x37,0x26 },
    { 0x38,0x2a,0x38,0x2a }, { 0x39,0x28,0x39,0x28 }, { 0x89,0x89,0x89,0x89 }, { 0x51,0x51,0x11,0x11 },
    { 0x57,0x57,0x17,0x17 }, { 0x45,0x45,0x05,0x05 }, { 0x52,0x52,0x12,0x12 }, { 0x54,0x54,0x14,0x14 },
    { 0x59,0x59,0x19,0x19 }, { 0x55,0x55,0x15,0x15 }, { 0x49,0x49,0x09,0x09 }, { 0x4f,0x4f,0x0f,0x0f },
    { 0x41,0x41,0x01,0x01 }, { 0x53,0x53,0x13,0x13 }, { 0x44,0x44,0x04,0x04 }, { 0x46,0x46,0x06,0x06 },
    { 0x48,0x48,0x08,0x08 }, { 0x47,0x47,0x07,0x07 }, { 0x4a,0x4a,0x0a,0x0a }, { 0x4b,0x4b,0x0b,0x0b },
    { 0x3b,0x3a,0x3b,0x3a }, { 0x4c,0x4c,0x0c,0x0c }, { 0x5a,0x5a,0x1a,0x1a }, { 0x58,0x58,0x18,0x18 },
    { 0x43,0x43,0x03,0x03 }, { 0x56,0x56,0x16,0x16 }, { 0x42,0x42,0x02,0x02 }, { 0x4e,0x4e,0x0e,0x0e },
    { 0x4d,0x4d,0x0d,0x0d }, { 0x2c,0x3c,0x2c,0x3c }, { 0x2e,0x3e,0x2e,0x3e }, { 0x2f,0x3f,0x2f,0x3f },
    { 0x00,0x00,0x00,0x00 }, { 0xb9,0xb9,0xb9,0xb9 }, { 0x00,0x00,0x00,0x00 }, { 0xb8,0xb8,0xb8,0xb8 },
    { 0x00,0x00,0x00,0x00 }, { 0xb7,0xb7,0xb7,0xb7 }, { 0x5c,0x7c,0x7f,0x1c }, { 0x3d,0x2b,0x3d,0x2b },
    { 0x30,0x29,0x30,0x29 }, { 0x2d,0x5f,0x2d,0x1f }, { 0x00,0x00,0x00,0x00 }, { 0xb6,0xb6,0xb6,0xb6 },
    { 0x00,0x00,0x00,0x00 }, { 0xb5,0xb5,0xb5,0xb5 }, { 0x00,0x00,0x00,0x00 }, { 0xb4,0xb4,0xb4,0xb4 },
    { 0x60,0x7e,0x60,0x7e }, { 0x5d,0x7d,0x1d,0x1d }, { 0x50,0x50,0x10,0x10 }, { 0x5b,0x7b,0x1b,0x1b },
    { 0x00,0x00,0x00,0x00 }, { 0xb3,0xb3,0xb3,0xb3 }, { 0xae,0xae,0xae,0xae }, { 0xb2,0xb2,0xb2,0xb2 },
    { 0xb0,0xb0,0xb0,0xb0 }, { 0xb1,0xb1,0xb1,0xb1 }, { 0x0d,0x0d,0x0d,0x0d }, { 0x8b,0x8b,0x8b,0x8b },
    { 0x00,0x00,0x00,0x00 }, { 0x27,0x22,0x27,0x22 }, { 0x00,0x00,0x00,0x00 }, { 0x00,0x00,0x00,0x00 },
    { 0x8d,0x8d,0x8d,0x8d }, { 0xa0,0xa0,0xa0,0xa0 }, { 0x00,0x00,0x00,0x00 }, { 0xad,0xad,0xad,0xad },
    { 0x95,0x95,0x95,0x95 }, { 0x8a,0x8a,0x8a,0x8a }, { 0x88,0x88,0x88,0x88 }, { 0x00,0x00,0x00,0x00 }
};

static void key_ready(int b)
{
    int mod = (m.mods & (A3_MOD_LSHIFT | A3_MOD_RSHIFT)) ? 1 : 0;
    mod |= (m.mods & A3_MOD_CTRL) ? 2 : 0;
    m.transchar = key_remap[b][mod];
    if (m.transchar != 0)
        m.strobe = 0x80;
    m.via[1].write_ca2(true);
    m.via[1].write_ca2(false);
}

/* --------------------------------------------------------------- paddles */

static void pdl_update()
{
    uint64_t now = m.clock.time;
    uint64_t ticks = (now - m.pdl_last) * 950000 / a3time::UNITS_PER_SECOND;
    if (!ticks) return;
    m.pdl_last += ticks * a3time::UNITS_PER_SECOND / 950000;
    if (!m.pdl_running) return;
    if (m.ramp_active) {
        if ((int64_t)ticks >= m.pdl_charge) {
            m.pdl_charge = 0;
            m.ramp_active = false;
            m.pdl_running = false;
        } else {
            m.pdl_charge -= (int)ticks;
        }
    } else {
        m.pdl_charge += (int)(ticks > 100000 ? 100000 : ticks);
    }
}

static void pdl_handler(int offset)
{
    pdl_update();
    switch (offset) {
    case 0x58: m.analog_sel &= ~1; break;
    case 0x59: m.analog_sel |= 1; break;
    case 0x5a: m.analog_sel &= ~4; break;
    case 0x5b: m.analog_sel |= 4; break;
    case 0x5c:
        m.ramp_active = false;
        m.pdl_charge = 0;
        m.pdl_running = true;
        m.pdl_last = m.clock.time;
        break;
    case 0x5d: {
        uint8_t pdlread;
        switch (m.analog_sel) {
        case 1: pdlread = m.joy[0]; break;
        case 2: pdlread = 255 - m.joy[1]; break;
        case 4: pdlread = m.joy[2]; break;
        case 5: pdlread = 255 - m.joy[3]; break;
        default: pdlread = 127; break;
        }
        /* help the ROM self-test */
        if (m.pdl_charge > 82) {
            m.pdl_charge += (pdlread * 7);
            m.pdl_charge -= 100;
        }
        m.ramp_active = true;
        m.pdl_running = true;
        m.pdl_last = m.clock.time;
        break;
    }
    case 0x5e: m.analog_sel &= ~2; break;
    case 0x5f: m.analog_sel |= 2; break;
    }
}

/* -------------------------------------------------------------------- I/O */

static uint8_t c0xx_r(uint32_t offset)
{
    uint8_t result = 0xFF;

    switch (offset & 0xf0) {
    case 0x00:
        if (offset < 0x08) {
            result = (m.transchar & 0x7f) | m.strobe;
        } else {
            /* modifier keys */
            result = 0x7c | (m.transchar & 0x80);
            if (m.strobe) result |= 1;
            if (m.mods & (A3_MOD_LSHIFT | A3_MOD_RSHIFT)) result |= 0x02;
            if (m.mods & A3_MOD_CTRL) result &= ~0x04;
            if (m.mods & A3_MOD_CAPS) result &= ~0x08;
            if (m.mods & A3_MOD_OPEN_APPLE) result &= ~0x10;
            if (m.mods & A3_MOD_SOLID_APPLE) result &= ~0x20;
        }
        break;
    case 0x10:
        m.strobe = 0;
        break;
    case 0x20:
        m.cnxx_slot = -1;
        break;
    case 0x30:
        bell_toggle();
        break;
    case 0x40:
        if (offset < 0x4e) m.c040_time = 200;
        break;
    case 0x50:
        if (offset < 0x58) {
            if (offset & 1) m.flags |= 1 << ((offset - 0x50) / 2);
            else m.flags &= ~(1 << ((offset - 0x50) / 2));
        } else {
            pdl_handler(offset);
        }
        break;
    case 0x90: case 0xa0: case 0xb0: case 0xc0:
        if (A3Card *c = m.slots[(offset >> 4) - 8])
            result = c->read_c0nx(offset & 0xf);
        break;
    case 0x60:
        switch (offset & 7) {
        case 0: result = (m.joybuttons & 1) ? 0x80 : 0x00; break;
        case 1: result = (m.joybuttons & 4) ? 0x80 : 0x00; break;
        case 2: result = (m.joybuttons & 2) ? 0x80 : 0x00; break;
        case 3: result = (m.joybuttons & 8) ? 0x80 : 0x00; break;
        case 4: case 5: result = 0x80; break;      /* no slot IRQs */
        case 6: pdl_update(); result = m.ramp_active ? 0x80 : 0x00; break;
        }
        break;
    case 0x70:
        result = rtc_read(m.via_0_b);
        break;
    case 0xd0:
        if (offset < 0xd8) {
            m.disk.control_dx(offset & 0xf, disk_now());
            result = 0x00;
        } else if (offset < 0xda) {
            m.smoothscr = offset & 1;
        } else if (offset == 0xda) {
            m.charwrt = false;
        } else if (offset == 0xdb) {
            m.charwrt = true;
        }
        break;
    case 0xe0:
        result = m.disk.read(offset & 0xf, disk_now());
        switch (offset) {
        case 0xe0: case 0xe1: m.va = offset & 1; break;
        case 0xe2: case 0xe3: m.vb = offset & 1; break;
        case 0xe4: case 0xe5: m.vc = offset & 1; break;
        }
        break;
    case 0xf0:
        if (offset < 0xf4) {
            result = m.acia.read(offset & 3, m.clock.time);
            if (m.acia.irq() != m.acia_irq) { m.acia_irq = m.acia.irq(); update_irq(); }
        }
        break;
    default:
        break;
    }
    return result;
}

static void c0xx_w(uint32_t offset, uint8_t data)
{
    switch (offset & 0xf0) {
    case 0x10:
        m.strobe = 0;
        break;
    case 0x20:
        m.cnxx_slot = -1;
        break;
    case 0x30:
        bell_toggle();
        break;
    case 0x90: case 0xa0: case 0xb0: case 0xc0:
        if (A3Card *c = m.slots[(offset >> 4) - 8])
            c->write_c0nx(offset & 0xf, data);
        break;
    case 0x40:
        if (offset < 0x4e) m.c040_time = 200;
        break;
    case 0x50:
        if (offset < 0x58) {
            if (offset & 1) m.flags |= 1 << ((offset - 0x50) / 2);
            else m.flags &= ~(1 << ((offset - 0x50) / 2));
        } else {
            pdl_handler(offset);
        }
        break;
    case 0x70:
        rtc_write(m.via_0_b, data);
        break;
    case 0xd0:
        if (offset < 0xd8) m.disk.control_dx(offset & 0xf, disk_now());
        else if (offset < 0xda) m.smoothscr = offset & 1;
        else if (offset == 0xda) m.charwrt = false;
        else if (offset == 0xdb) m.charwrt = true;
        break;
    case 0xe0:
        m.disk.write(offset & 0xf, data, disk_now());
        break;
    case 0xf0:
        if (offset < 0xf4) {
            m.acia.write(offset & 3, data, m.clock.time);
            if (m.acia.irq() != m.acia_irq) { m.acia_irq = m.acia.irq(); update_irq(); }
        }
        break;
    default:
        break;
    }
}

/* ------------------------------------------------------------------- bus */

/* What a bus access is, for timing=documented (NClock.hpp): FSPACE is the clock
   chip (C07x), the ACIA (C0Fx) and the VIAs (FFDx, FFEx); RAMEN is off for
   the rest of I/O, the cards' space and the ROM. */
static inline void bus_access(A3Access a) { m.clock.access = a; }
static inline A3Access c0xx_access(uint32_t offset)
{
    return ((offset & 0xf0) == 0x70 || (offset & 0xf0) == 0xf0) ? A3_ACC_FSPACE : A3_ACC_OTHER;
}

uint8_t MMU::read(uint32_t offset)
{
    offset &= 0xffff;

    /* /INH: a card takes the address over */
    if (m.inh_mask)
        for (int i = 1; i <= 4; i++)
            if ((m.inh_mask & (1 << i)) && m.slots[i]->inh_check((uint16_t)offset, false)) {
                bus_access(A3_ACC_OTHER);
                return m.slots[i]->read_inh((uint16_t)offset);
            }

    /* (zp),y or (zp,x) read */
    if ((m.indir_bank & 0x80) && offset >= 0x100)
        return *get_indexed_addr(offset);

    if (offset < 0x100) {
        uint8_t rv = *get_zpa_addr(offset);
        if (!m.sync && m.via_0_b >= 0x18 && m.via_0_b <= 0x1F) {
            /* fetch the "X byte" */
            m.indir_bank = *bankaddr(~0, m.zpa ^ 0x0C00) & 0x8f;
        }
        return rv;
    }
    if (offset < 0x200) return m.bank2[offset - 0x100];
    if (offset < 0x2000) return m.bank3[offset - 0x200];
    if (offset < 0xa000) return m.bank4[offset - 0x2000];
    if (offset < 0xc000) return m.bank5[offset - 0xa000];
    if (offset < 0xc100) {
        if (m.via_0_a & ENV_IOENABLE) {
            bus_access(c0xx_access(offset));
            return c0xx_r(offset - 0xc000);
        }
        return m.bank8[offset - 0xc000];
    }
    if (offset < 0xc500) {
        if (!(m.via_0_a & ENV_IOENABLE)) return m.bank9[offset - 0xc100];
        bus_access(A3_ACC_OTHER);
        if (A3Card *c = m.slots[(offset >> 8) & 7]) {
            if (c->take_c800()) m.cnxx_slot = (offset >> 8) & 7;
            return c->read_cnxx(offset & 0xff);
        }
        return 0xff;
    }
    if (offset < 0xc800) return m.bank10[offset - 0xc500];
    if (offset < 0xd000) {
        if (!(m.via_0_a & ENV_IOENABLE)) return m.bank11[offset - 0xc800];
        bus_access(A3_ACC_OTHER);
        if (offset == 0xcfff) m.cnxx_slot = -1;
        if (m.cnxx_slot > 0 && m.slots[m.cnxx_slot])
            return m.slots[m.cnxx_slot]->read_c800(offset & 0x7ff);
        return 0xff;
    }
    if (offset < 0xf000) return m.bank6[offset - 0xd000];

    if (offset >= 0xffc0 && offset <= 0xffcf)
        return m.bank7wr[offset - 0xf000];
    if (offset >= 0xffd0 && offset <= 0xffdf && (m.via_1_a & 0x40)) {
        bus_access(A3_ACC_FSPACE);
        return m.via[0].read(offset);
    }
    if (offset >= 0xffe0 && offset <= 0xffef && (m.via_1_a & 0x40)) {
        bus_access(A3_ACC_FSPACE);
        return m.via[1].read(offset);
    }
    if (m.via_0_a & ENV_ROMENABLE) bus_access(A3_ACC_OTHER);
    return m.bank7rd[offset - 0xf000];
}

void MMU::write(uint32_t offset, uint8_t data)
{
    offset &= 0xffff;

    if ((m.indir_bank & 0x80) && offset >= 0x100) {
        *get_indexed_addr(offset) = data;
        return;
    }

    /* /INH (after the indirect write, as MAME has it) */
    if (m.inh_mask)
        for (int i = 1; i <= 4; i++)
            if ((m.inh_mask & (1 << i)) && m.slots[i]->inh_check((uint16_t)offset, true)) {
                bus_access(A3_ACC_OTHER);
                m.slots[i]->write_inh((uint16_t)offset, data);
                return;
            }

    if (offset < 0x100) { *get_zpa_addr(offset) = data; return; }
    if (offset < 0x200) { m.bank2[offset - 0x100] = data; return; }
    if (offset < 0x2000) { m.bank3[offset - 0x200] = data; return; }
    if (offset < 0xa000) { m.bank4[offset - 0x2000] = data; return; }
    if (offset < 0xc000) { m.bank5[offset - 0xa000] = data; return; }
    bool wp = (m.via_0_a & ENV_WRITEPROT) != 0;
    bool io = (m.via_0_a & ENV_IOENABLE) != 0;
    if (offset < 0xc100) {
        if (io) { bus_access(c0xx_access(offset)); c0xx_w(offset - 0xc000, data); }
        else if (!wp) m.bank8[offset - 0xc000] = data;
        return;
    }
    if (offset < 0xc500) {
        if (!io) {
            if (!wp) m.bank9[offset - 0xc100] = data;
        } else if (A3Card *c = m.slots[(offset >> 8) & 7]) {
            bus_access(A3_ACC_OTHER);
            if (c->take_c800()) m.cnxx_slot = (offset >> 8) & 7;
            c->write_cnxx(offset & 0xff, data);
        }
        return;
    }
    if (offset < 0xc800) {
        if (!wp) m.bank10[offset - 0xc500] = data;
        return;
    }
    if (offset < 0xd000) {
        if (!io) {
            if (!wp) m.bank11[offset - 0xc800] = data;
        } else {
            bus_access(A3_ACC_OTHER);
            if (offset == 0xcfff) m.cnxx_slot = -1;
            if (m.cnxx_slot > 0 && m.slots[m.cnxx_slot])
                m.slots[m.cnxx_slot]->write_c800(offset & 0x7ff, data);
        }
        return;
    }
    if (offset < 0xf000) {
        if (!wp) m.bank6[offset - 0xd000] = data;
        return;
    }
    if (offset >= 0xffc0 && offset <= 0xffcf) {
        if (!wp) m.bank7wr[offset - 0xf000] = data;
    } else if (offset >= 0xffd0 && offset <= 0xffdf && (m.via_1_a & 0x40)) {
        bus_access(A3_ACC_FSPACE);
        m.via[0].write(offset, data);
    } else if (offset >= 0xffe0 && offset <= 0xffef && (m.via_1_a & 0x40)) {
        bus_access(A3_ACC_FSPACE);
        m.via[1].write(offset, data);
    } else if (!wp) {
        m.bank7wr[offset - 0xf000] = data;
    }
}

void MMU::sync_begin()
{
    /* timing=documented: the status PROM 342-0043 (U174) pulls RDY low
       (through the 74LS05 U164) on the opcode fetch (SYNC) in 2 MHz mode
       while ABK4, the extended bank latch's (LS399 U10) flag, is still on
       after an extended (zp),Y or (zp,X) access. The latch is clocked back
       to the bank register in SYNC's Q3* half (LS51 U136, CLKBK), so the
       fetch is run once more, from the right bank (wire list, Level 2
       Service Reference Manual) */
    if (m.clock.documented && (m.indir_bank & 0x80) && !m.clock.slow)
        m.clock.rdy_hold = true;
    m.sync = true;
    m.indir_bank = 0;
}

void MMU::sync_end()
{
    m.sync = false;
}

/* ------------------------------------------------------------------ video */

static void write_charmem()
{
    static const uint32_t screen_hole_map[] = {
        0x478, 0x4f8, 0x578, 0x5f8, 0x678, 0x6f8, 0x778, 0x7f8
    };
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 4; j++) {
            int addr = 0x7f & *bankaddr(~0, screen_hole_map[i] + 0x400 + j + 0);
            uint8_t val = *bankaddr(~0, screen_hole_map[i] + j + 0);
            m.char_mem[((addr * 8) + ((i & 3) * 2) + 0) & 0x7ff] = val;

            addr = 0x7f & *bankaddr(~0, screen_hole_map[i] + 0x400 + j + 4);
            val = *bankaddr(~0, screen_hole_map[i] + j + 4);
            m.char_mem[((addr * 8) + ((i & 3) * 2) + 1) & 0x7ff] = val;
        }
    }
}

static bool flash_on()
{
    return ((a3_time_us() * 4 / 1000000) & 1) != 0;
}

/* Each mode draws the screen's lines Y0 to Y1 - 1. */

static void text40(int y0, int y1)
{
    const uint8_t *ram = m.ram;
    bool flash = flash_on();
    for (int line = y0; line < y1; line++) {
        int y = line >> 3, row = line & 7;
        for (int x = 0; x < 40; x++) {
            uint32_t offset = m.ram_size - 0x8000 + text_map[y] + x + (m.flags & VAR_VM2 ? 0x0400 : 0);
            uint8_t ch = ram[offset];
            uint8_t fg, bg;
            if ((m.flags & VAR_VM0) && (m.via_1_a & 0x40)) {
                offset = m.ram_size - 0x8000 + text_map[y] + x + (m.flags & VAR_VM2 ? 0 : 0x0400);
                bg = ram[offset] & 0x0F;
                fg = (ram[offset] >> 4) & 0x0F;
            } else {
                bg = BLACK;
                fg = WHITE;
            }
            const uint8_t *char_data = &m.char_mem[(ch & 0x7F) * 8];
            uint8_t *dest = &m.screen[line * A3_SCREEN_W + x * 14];
            bool inv = !(ch & 0x80) && (!(char_data[row] & 0x80) || flash);
            for (int col = 0; col < 7; col++) {
                bool bit = char_data[row] & (1 << col);
                uint8_t c = (bit != inv) ? fg : bg;
                dest[col * 2] = dest[col * 2 + 1] = c;
            }
        }
    }
}

static void text80(int y0, int y1)
{
    const uint8_t *ram = m.ram;
    bool flash = flash_on();
    for (int line = y0; line < y1; line++) {
        int y = line >> 3, row = line & 7;
        for (int x = 0; x < 40; x++) {
            uint32_t offset = m.ram_size - 0x8000 + text_map[y] + x;
            for (int half = 0; half < 2; half++) {
                uint8_t ch = ram[offset + (half ? 0x400 : 0)];
                const uint8_t *char_data = &m.char_mem[(ch & 0x7F) * 8];
                uint8_t *dest = &m.screen[line * A3_SCREEN_W + x * 14 + half * 7];
                bool inv = !(ch & 0x80) && (!(char_data[row] & 0x80) || flash);
                for (int col = 0; col < 7; col++) {
                    bool bit = char_data[row] & (1 << col);
                    dest[col] = (bit != inv) ? GREEN : BLACK;
                }
            }
        }
    }
}

static int smooth_line(int y)
{
    if (!m.smoothscr) return y;
    int smooth = m.va | (m.vb << 1) | (m.vc << 2);
    return (y & ~7) + (((y % 8) + smooth) & 7);
}

static void graphics_hgr(int y0, int y1)
{
    for (int y = y0; y < y1; y++) {
        int ly = smooth_line(y);
        const uint8_t *pix = (m.flags & VAR_VM2) ? &m.ram[m.hgr_map[ly]] : &m.ram[m.hgr_map[ly] - 0x2000];
        uint8_t *ptr = &m.screen[y * A3_SCREEN_W];
        for (int i = 0; i < 40; i++) {
            uint8_t b = *pix++;
            for (int x = 0; x < 7; x++) {
                ptr[0] = ptr[1] = (b & 1) ? WHITE : BLACK;
                ptr += 2;
                b >>= 1;
            }
        }
    }
}

/* Apple II lo-res, in Apple II emulation only (video mode ROM 342-0032's
   AIILORES): the 40-column text page's bytes as two blocks each, the low
   nibble above, in the Apple II's 16 colours */
static void graphics_lores(int y0, int y1)
{
    for (int line = y0; line < y1; line++) {
        int y = line >> 3, half = (line & 7) >> 2;
        uint32_t base = m.ram_size - 0x8000 + text_map[y] + (m.flags & VAR_VM2 ? 0x0400 : 0);
        uint8_t *dest = &m.screen[line * A3_SCREEN_W];
        for (int x = 0; x < 40; x++) {
            uint8_t c = (uint8_t)(16 + ((m.ram[base + x] >> (half * 4)) & 0x0f));
            memset(dest + x * 14, c, 14);
        }
    }
}

static void graphics_chgr(int y0, int y1)
{
    for (int y = y0; y < y1; y++) {
        int ly = smooth_line(y);
        const uint8_t *pix, *col;
        if (m.flags & VAR_VM2) {
            pix = &m.ram[m.hgr_map[ly] + 0x2000];
            col = &m.ram[m.hgr_map[ly] + 0x4000];
        } else {
            pix = &m.ram[m.hgr_map[ly] - 0x2000];
            col = &m.ram[m.hgr_map[ly]];
        }
        uint8_t *ptr = &m.screen[y * A3_SCREEN_W];
        for (int i = 0; i < 40; i++) {
            uint8_t bg = (*col & 0x0F) + 16;
            uint8_t fg = ((*col >> 4) & 0x0F) + 16;
            uint8_t b = *pix;
            for (int x = 0; x < 7; x++) {
                ptr[0] = ptr[1] = (b & 1) ? fg : bg;
                ptr += 2;
                b >>= 1;
            }
            pix++;
            col++;
        }
    }
}

static void graphics_shgr(int y0, int y1)
{
    for (int y = y0; y < y1; y++) {
        int ly = smooth_line(y);
        const uint8_t *p1, *p2;
        if (m.flags & VAR_VM2) {
            p1 = &m.ram[m.hgr_map[ly] + 0x2000];
            p2 = &m.ram[m.hgr_map[ly] + 0x4000];
        } else {
            p1 = &m.ram[m.hgr_map[ly] - 0x2000];
            p2 = &m.ram[m.hgr_map[ly]];
        }
        uint8_t *ptr = &m.screen[y * A3_SCREEN_W];
        for (int i = 0; i < 40; i++) {
            uint8_t b1 = *p1++, b2 = *p2++;
            for (int x = 0; x < 7; x++) { *ptr++ = (b1 & 1) ? WHITE : BLACK; b1 >>= 1; }
            for (int x = 0; x < 7; x++) { *ptr++ = (b2 & 1) ? WHITE : BLACK; b2 >>= 1; }
        }
    }
}

static void graphics_chires(int y0, int y1)
{
    for (int y = y0; y < y1; y++) {
        int ly = smooth_line(y);
        uint8_t *pen = &m.screen[y * A3_SCREEN_W];
        for (int i = 0; i < 20; i++) {
            uint8_t p1, p2, p3, p4;
            if (m.flags & VAR_VM2) {
                p1 = m.ram[m.hgr_map[ly] + 0x2000 + i * 2];
                p2 = m.ram[m.hgr_map[ly] + 0x4000 + i * 2];
                p3 = m.ram[m.hgr_map[ly] + 0x2000 + i * 2 + 1];
                p4 = m.ram[m.hgr_map[ly] + 0x4000 + i * 2 + 1];
            } else {
                p1 = m.ram[m.hgr_map[ly] - 0x2000 + i * 2];
                p2 = m.ram[m.hgr_map[ly] + i * 2];
                p3 = m.ram[m.hgr_map[ly] - 0x2000 + i * 2 + 1];
                p4 = m.ram[m.hgr_map[ly] + i * 2 + 1];
            }
            uint8_t c[7] = {
                (uint8_t)(p1 & 0x0f),
                (uint8_t)(((p1 >> 4) & 0x07) | ((p2 & 1) << 3)),
                (uint8_t)((p2 >> 1) & 0x0F),
                (uint8_t)(((p2 >> 5) & 0x03) | ((p3 & 3) << 2)),
                (uint8_t)((p3 >> 2) & 0x0F),
                (uint8_t)(((p3 >> 6) & 0x01) | ((p4 << 1) & 0xe)),
                (uint8_t)((p4 >> 3) & 0x0F),
            };
            /* MAME draws these with the text palette (pens 0-15) */
            for (int k = 0; k < 7; k++)
                pen[k * 4] = pen[k * 4 + 1] = pen[k * 4 + 2] = pen[k * 4 + 3] = c[k];
            pen += 28;
        }
    }
}

int a3_video_mode(void)
{
    /* VIA E port A bit 6 low (AIISW*): Apple II emulation. Its modes (video
       mode ROM 342-0032): TEXT is 40-column text whatever MIX and HIRES
       are; else hi-res or lo-res, with MIX the bottom four text lines */
    if (!(m.via_1_a & 0x40)) {
        if (m.flags & VAR_VM0) return 0;
        if (m.flags & VAR_VM3) return (m.flags & VAR_VM1) ? 8 : 2;
        return (m.flags & VAR_VM1) ? 7 : 6;
    }
    switch (m.flags & (VAR_VM3 | VAR_VM1 | VAR_VM0)) {
    case 0: case VAR_VM0: return 0;
    case VAR_VM1: case VAR_VM1 | VAR_VM0: return 1;
    case VAR_VM3: return 2;
    case VAR_VM3 | VAR_VM0: return 3;
    case VAR_VM3 | VAR_VM1: return 4;
    default: return 5;
    }
}

/* Draws the screen up to line Y (not included) from where it got to, in
   the mode and from the memory as they are now: called as each visible
   line starts (as MAME's partial updates do), so a program that changes
   the mode or the screen partway down a frame is shown as it would be. */
static void render_to(int y)
{
    if (!m.ram || y <= m.render_y) return;
    int y0 = m.render_y;
    switch (a3_video_mode()) {
    case 0: text40(y0, y); break;
    case 1: text80(y0, y); break;
    case 2: graphics_hgr(y0, y); break;
    case 3: graphics_chgr(y0, y); break;
    case 4: graphics_shgr(y0, y); break;
    case 5: graphics_chires(y0, y); break;
    case 6: graphics_lores(y0, y); break;
    default: {
        /* Apple II mixed: graphics, and text from line 160 (ROM 342-0032's
           MIX * V2 * V4) */
        int split = y < 160 ? y : 160;
        if (y0 < split) {
            if (a3_video_mode() == 7) graphics_lores(y0, split);
            else graphics_hgr(y0, split);
        }
        if (y > 160) text40(y0 > 160 ? y0 : 160, y);
        break;
    }
    }
    m.render_y = y;
}

/* ------------------------------------------------------------------ sound */

static int32_t audio_level()
{
    /* the bell and the 6-bit DAC at the levels MAME 0.281 plays them
       (measured from its -wavwrite output: a full DAC swing is about
       17000, the bell, routed at 0.99 to the DAC's 0.125, as loud as
       the output goes) */
    int32_t level = m.bell_state * 30000 + (int32_t)(m.via_1_b & 0x3f) * 17000 / 63;
    for (int i = 1; i <= 4; i++)
        if (m.slots[i]) level += m.slots[i]->sound_level();
    return level;
}

static void audio_push(int16_t s)
{
    int next = (m.audio_head + 1) % (int)(sizeof(m.audio_buf) / sizeof(m.audio_buf[0]));
    if (next == m.audio_tail) return;   /* full: drop */
    m.audio_buf[m.audio_head] = s;
    m.audio_head = next;
}

static void audio_advance()
{
    uint64_t now = m.clock.time;
    if (now <= m.audio_last) return;
    uint64_t dt = now - m.audio_last;
    m.audio_last = now;
    int32_t level = audio_level();
    /* period in units * hz: one sample = UNITS_PER_SECOND units / hz */
    uint64_t period = a3time::UNITS_PER_SECOND;
    dt *= (uint64_t)m.audio_hz;
    while (dt) {
        uint64_t room = period - m.audio_acc_units;
        uint64_t step = dt < room ? dt : room;
        m.audio_acc_level += (int64_t)level * (int64_t)(step / 1024);
        m.audio_acc_units += step;
        dt -= step;
        if (m.audio_acc_units >= period) {
            int32_t avg = (int32_t)(m.audio_acc_level / (int64_t)(period / 1024));
            m.audio_acc_units = 0;
            m.audio_acc_level = 0;
            /* remove DC so a silent bell sits at zero */
            m.dc += (avg - m.dc) / 256;
            int32_t s = avg - m.dc;
            if (s > 32767) s = 32767;
            if (s < -32768) s = -32768;
            audio_push((int16_t)s);
        }
    }
}

/* ----------------------------------------------------------------- reset */

static void machine_reset()
{
    m.indir_bank = 0;
    m.sync = false;
    m.bell_state = 0;
    m.c040_time = 0;
    m.strobe = 0;
    m.analog_sel = 0;
    m.ramp_active = false;
    m.pdl_running = false;
    m.charwrt = false;
    m.disk.reset();
    m.acia.reset(m.clock.time);
    m.acia_irq = false;
    m.cnxx_slot = -1;
    for (int i = 1; i <= 4; i++)
        if (m.slots[i]) m.slots[i]->reset();
}

static void cpu_reset()
{
    m.core->reset(&m.cpu);
}

void a3_set_rom(const uint8_t *rom)
{
    memcpy(m.rom, rom, sizeof(m.rom));
}

int a3_init(const uint8_t *rom, int ram_kb)
{
    memcpy(m.rom, rom, sizeof(m.rom));
    for (int i = 0; i < 32; i++) {
        m.palette[i] = (apple3_palette[i * 3] * 17u) << 16 |
                       (apple3_palette[i * 3 + 1] * 17u) << 8 |
                       (apple3_palette[i * 3 + 2] * 17u);
    }
    for (int i = 0; i < 24; i++) {
        uint32_t v = text_map[i] - 0x0400;
        for (int j = 0; j < 8; j++)
            m.hgr_map[i * 8 + j] = 0x2000 + v + j * 0x400;
    }
    a3_set_ram(ram_kb);
    m.cpu.mmu = &m.mmu;
    if (!m.core) m.core = a3_cpu_create(&m.clock);

    m.via[0].ctx = m.via[1].ctx = &m;
    m.via[0].out_a = via0_out_a;
    m.via[0].out_b = via0_out_b;
    m.via[1].out_a = via1_out_a;
    m.via[1].out_b = via1_out_b;
    m.via[1].in_a_hook = via1_in_a;
    m.via[1].in_b_hook = via1_in_b;
    m.via[0].irq_changed = m.via[1].irq_changed = via_irq;

    a3_power_on();
    return 0;
}

void a3_set_ram(int ram_kb)
{
    if (ram_kb != 128 && ram_kb != 512) ram_kb = 256;
    m.next_ram_size = ram_kb * 1024;
}

int a3_ram_kb(void) { return (m.ram_size ? m.ram_size : m.next_ram_size) / 1024; }

void a3_power_on(void)
{
    if (m.ram_size != m.next_ram_size) {
        free(m.ram);
        m.ram_size = m.next_ram_size;
        m.ram = (uint8_t *)malloc(m.ram_size);
    }
    memset(m.ram, 0xff, m.ram_size);   /* as MAME (and close to real DRAM) */
    memset(m.char_mem, 0, sizeof(m.char_mem));
    memset(m.rtc_regs, 0, sizeof(m.rtc_regs));
    memset(m.rtc_prev, 0, sizeof(m.rtc_prev));
    m.rtc_ms = 0;
    m.rtc_cmp = false;
    m.rtc_next = m.clock.time;
    m.pb6_line = m.clock.time / a3time::UNITS_PER_LINE;
    m.render_y = 0;
    memset(m.keys_down, 0, sizeof(m.keys_down));
    m.last_b = -1;
    m.anykeydown = false;
    m.flags = 0;
    m.via_0_a = 0xff;
    m.via_0_b = 0;
    m.via_1_a = 0xff;
    m.via_1_b = 0;
    m.va = m.vb = m.vc = 0;
    m.smoothscr = 0;
    m.reset_latch = m.nmi_latch = false;
    m.via[0].reset();
    m.via[1].reset();
    /* VIA reset drove the ports high (all inputs) */
    m.via_0_a = 0xff;
    m.via_1_a = 0xff;
    update_memory();
    machine_reset();
    update_irq();
    cpu_reset();
}

void a3_reset_key(int with_ctrl)
{
    if (!m.core || !(m.via_0_a & ENV_NMIENABLE)) return;
    if (with_ctrl) {
        cpu_reset();
    } else {
        m.cpu.nmi_pending = true;
    }
}

/* -------------------------------------------------------------- running */

static void step_devices()
{
    /* VIA timers run at 1.0227 MHz */
    uint64_t now = m.clock.time;
    uint64_t ticks = (now - m.via_last) / UNITS_PER_VIA_TICK;
    if (ticks) {
        m.via_last += ticks * UNITS_PER_VIA_TICK;
        m.via[0].tick((uint32_t)ticks);
        m.via[1].tick((uint32_t)ticks);
    }

    /* the second 6522's PB6 goes low as each visible line starts (MAME's
       scanstart_cb), which its T2 can count */
    uint64_t line = now / a3time::UNITS_PER_LINE;
    if (line != m.pb6_line) {
        if (m.via[1].acr & 0x20)
            for (uint64_t l = m.pb6_line + 1; l <= line; l++)
                if (l % a3time::LINES < 192) m.via[1].pb6_falling();
        m.pb6_line = line;
        /* and the line is drawn */
        int v = (int)(line % a3time::LINES);
        if (v == 0) m.render_y = 0;
        if (v < 192) render_to(v + 1);
    }

    /* cards with a processor of their own (the Applicard's Z80) */
    for (int i = 1; i <= 4; i++)
        if (m.slots[i]) m.slots[i]->run(now);

    /* the serial port */
    m.acia.step(now);
    if (m.acia.irq() != m.acia_irq) {
        m.acia_irq = m.acia.irq();
        update_irq();
    }

    /* the C040 beep: 2 kHz square wave for 200 half periods */
    if (now >= m.c040_next) {
        m.c040_next = now + a3time::UNITS_PER_SECOND / 2000;
        if (m.c040_time > 0) {
            bell_toggle();
            m.c040_time--;
        }
    }

    /* the clock chip's thousandths, for its interrupts */
    while (now >= m.rtc_next) {
        m.rtc_next += a3time::UNITS_PER_SECOND / 1000;
        rtc_tick();
    }

    /* key repeat */
    if (m.anykeydown && m.repeat_at && now >= m.repeat_at) {
        m.repeat_at = now + a3time::UNITS_PER_SECOND /
                            ((m.mods & A3_MOD_SOLID_APPLE) ? 30 : 10);
        m.strobe = 0x80;
        m.via[1].write_ca2(true);
        m.via[1].write_ca2(false);
    }
}

void a3_run_frame(void)
{
    if (!m.core) return;
    /* runs from the start of a frame (line 0) to the next */
    uint64_t start = m.clock.time - m.clock.frame_pos;
    uint64_t vbl = start + VBL_START;
    uint64_t end = start + a3time::UNITS_PER_FRAME;

    while (m.clock.time < end) {
        if (!m.in_vblank && m.clock.time >= vbl) {
            m.in_vblank = true;
            render_to(192);
            m.via[1].write_cb1(true);
            m.via[1].write_cb2(true);
        }
        if (m.trace)
            fprintf(stderr, "%04X A=%02X X=%02X Y=%02X S=%02X P=%02X env=%02X zp=%02X b=%02X\n",
                    m.cpu.pc, m.cpu.a_lo, m.cpu.x_lo, m.cpu.y_lo, m.cpu.sp_lo, m.cpu.p,
                    m.via_0_a, m.via_0_b, m.via_1_a);
        if (m.dma_mask) {
            /* a card holds the bus: the 6502 waits, time goes on */
            for (int i = 0; i < 8; i++) m.clock.incr_cycles();
        } else {
            m.core->execute_next(&m.cpu);
        }
        step_devices();
    }

    /* line 0: vertical blank ends */
    m.in_vblank = false;
    m.via[1].write_cb1(false);
    m.via[1].write_cb2(false);
    /* do the font upload at the end of VBL, not the start */
    if (m.charwrt)
        write_charmem();
    m.disk.frame(disk_now());
    audio_advance();
}

uint64_t a3_cycles(void) { return m.clock.cycles; }
void a3_set_documented_timing(int on) { m.clock.documented = on != 0; }
uint64_t a3_time_us(void) { return m.clock.time * 1000000 / a3time::UNITS_PER_SECOND; }
const uint8_t *a3_screen(void) { return m.screen; }
const uint32_t *a3_palette(void) { return m.palette; }

int a3_screen_text(char *out, int size)
{
    int n = 0;
    bool col80 = a3_video_mode() == 1;
    for (int y = 0; y < 24; y++) {
        for (int x = 0; x < (col80 ? 80 : 40); x++) {
            uint32_t off = m.ram_size - 0x8000 + text_map[y];
            uint8_t ch;
            if (col80) ch = m.ram[off + (x >> 1) + ((x & 1) ? 0x400 : 0)];
            else ch = m.ram[off + x + ((m.flags & VAR_VM2) ? 0x400 : 0)];
            ch &= 0x7f;
            if (ch < 0x20 || ch == 0x7f) ch = ' ';
            if (n < size - 1) out[n++] = (char)ch;
        }
        if (n < size - 1) out[n++] = '\n';
    }
    out[n] = 0;
    return n;
}

/* ------------------------------------------------------------- keyboard */

void a3_set_modifiers(int mods)
{
    m.mods = mods;
}

void a3_key(int b, int down)
{
    if (b < 0 || b >= 80) return;
    if (down) {
        if (!m.keys_down[b]) {
            m.keys_down[b] = 1;
            if (m.last_b != b) {
                m.last_b = b;
                key_ready(b);
            }
        }
    } else {
        m.keys_down[b] = 0;
    }
    bool any = false;
    for (int i = 0; i < 80; i++) any |= m.keys_down[i] != 0;
    if (!any) m.last_b = -1;
    if (any != m.anykeydown) {
        m.anykeydown = any;
        m.repeat_at = any ? m.clock.time + a3time::UNITS_PER_SECOND / 2 : 0;
    } else if (down && any) {
        m.repeat_at = m.clock.time + a3time::UNITS_PER_SECOND / 2;
    }
}

void a3_joystick(int n, int x, int y, int buttons)
{
    if (n < 0 || n > 1) return;
    m.joy[n * 2] = (uint8_t)x;
    m.joy[n * 2 + 1] = (uint8_t)y;
    m.joybuttons = (uint8_t)((m.joybuttons & ~(n ? 0x0c : 0x03)) | ((buttons & 3) << (n * 2)));
}

/* ----------------------------------------------------------------- disks */

int a3_mount(int drive, const char *path, int read_only)
{
    if (drive < 0 || drive >= A3_DRIVES) return -1;
    return m.disk.drives[drive].mount(path, read_only != 0) ? 0 : -1;
}

void a3_eject(int drive)
{
    if (drive >= 0 && drive < A3_DRIVES) m.disk.drives[drive].unmount();
}

int a3_flush(int drive)
{
    if (drive < 0 || drive >= A3_DRIVES) return -1;
    return m.disk.drives[drive].flush() ? 0 : -1;
}

const char *a3_disk_path(int drive)
{
    if (drive < 0 || drive >= A3_DRIVES || !m.disk.drives[drive].mounted) return nullptr;
    return m.disk.drives[drive].media.filename.c_str();
}

const char *a3_disk_name(int drive)
{
    if (drive < 0 || drive >= A3_DRIVES || !m.disk.drives[drive].mounted) return nullptr;
    return m.disk.drives[drive].media.filestub.c_str();
}

int a3_disk_active(void) { return m.disk.active_drive(); }

/* ----------------------------------------------------------------- slots */

/* ------------------------------------------------------------- slot bus */

void a3bus_set_irq(int slot, bool on)
{
    uint8_t mask = on ? (uint8_t)(m.irq_mask | (1 << slot)) : (uint8_t)(m.irq_mask & ~(1 << slot));
    if (mask == m.irq_mask) return;
    m.irq_mask = mask;
    /* MAME: m_via[0]->write_ca1(!state) */
    m.via[0].write_ca1(mask == 0);
}

void a3bus_set_dma(int slot, bool on)
{
    if (on) m.dma_mask |= (uint8_t)(1 << slot);
    else m.dma_mask &= (uint8_t)~(1 << slot);
}

uint8_t a3bus_dma_read(uint16_t addr) { return m.mmu.read(addr); }
void a3bus_dma_write(uint16_t addr, uint8_t data) { m.mmu.write(addr, data); }
uint64_t a3bus_time() { return m.clock.time; }
uint8_t a3bus_paddle(int n) { return m.joy[n & 3]; }
uint8_t a3bus_buttons() { return m.joybuttons; }
void a3bus_sound_changed() { audio_advance(); }
void a3bus_mouse(int *x, int *y, bool *button) { *x = m.mouse_x; *y = m.mouse_y; *button = m.mouse_button; }

void a3_mouse(int dx, int dy, int button)
{
    m.mouse_x += dx;
    m.mouse_y += dy;
    m.mouse_button = button != 0;
}

static void slots_changed()
{
    m.inh_mask = 0;
    for (int i = 1; i <= 4; i++)
        if (m.slots[i] && m.slots[i]->uses_inh()) m.inh_mask |= (uint8_t)(1 << i);
    for (int i = 1; i <= 4; i++)
        if (!m.slots[i]) {
            m.dma_mask &= (uint8_t)~(1 << i);
            a3bus_set_irq(i, false);
        }
}

/* the hard-disk card (one at a time: the CFFA, the Focus Drive or the
   CMS SCSI card) */
static A3Card *hd_card()
{
    for (int i = 1; i <= 4; i++)
        if (m.slots[i] && m.slots[i]->hard_disk(0))
            return m.slots[i];
    return nullptr;
}

static bool is_hd_card(const char *card)
{
    return !strcmp(card, "cffa2") || !strcmp(card, "focusdrive") || !strcmp(card, "cmsscsi");
}

int a3_slot_set(int slot, const char *card, const uint8_t *rom, int rom_size)
{
    if (slot < 1 || slot > 4) return -1;
    if (m.slots[slot]) {
        m.slots[slot]->flush();
        delete m.slots[slot];
        m.slots[slot] = nullptr;
    }
    m.cnxx_slot = -1;
    slots_changed();
    if (!card || !card[0]) return 0;
    if (is_hd_card(card) && hd_card()) return -1;   /* one hard-disk card */
    if (!strcmp(card, "cffa2")) {
        if (!rom || rom_size != 4096) return -1;
        m.slots[slot] = new A3Cffa2(rom);
    } else if (!strcmp(card, "focusdrive")) {
        if (!rom || rom_size != 4096) return -1;
        m.slots[slot] = new A3FocusDrive(rom);
    } else if (!strcmp(card, "softcard3")) {
        if (!rom || rom_size != 256) return -1;
        m.slots[slot] = new A3SoftCard3(rom);
    } else if (!strcmp(card, "cmsscsi")) {
        if (!rom || rom_size != 8192) return -1;
        m.slots[slot] = new A3CmsScsi(rom);
    } else if (!strcmp(card, "mouse")) {
        /* the EPROM, then the 68705's */
        if (!rom || rom_size != 4096) return -1;
        m.slots[slot] = new A3Mouse(rom, rom + 2048);
    } else if (!strcmp(card, "mockingboard")) {
        m.slots[slot] = new A3Mockingboard();
    } else if (!strcmp(card, "titan3plus2")) {
        m.slots[slot] = new A3Titan3Plus2();
    } else if (!strcmp(card, "grafex")) {
        m.slots[slot] = new A3Grafex();
    } else if (!strcmp(card, "applicard")) {
        if (!rom || rom_size != 2048) return -1;
        m.slots[slot] = new A3Applicard(rom);
    } else if (!strcmp(card, "thclock")) {
        if (!rom || rom_size != 2048) return -1;
        m.slots[slot] = new A3ThunderClock(rom);
    } else {
        return -1;
    }
    m.slots[slot]->slot = slot;
    slots_changed();
    m.slots[slot]->reset();
    return 0;
}

int a3_grafex_screen(const uint8_t **dots, int *w, int *h)
{
    static std::vector<uint8_t> picture;
    for (int i = 1; i <= 4; i++)
        if (m.slots[i] && !strcmp(m.slots[i]->name(), "grafex")) {
            bool on = static_cast<A3Grafex *>(m.slots[i])->gdc.picture(picture, w, h);
            *dots = picture.data();
            return on ? 1 : 0;
        }
    return -1;
}

const char *a3_slot_card(int slot)
{
    if (slot < 1 || slot > 4 || !m.slots[slot]) return nullptr;
    return m.slots[slot]->name();
}

int a3_hd_mount(int unit, const char *path, int read_only)
{
    A3Card *c = hd_card();
    A3AtaDisk *d = c ? c->hard_disk(unit) : nullptr;
    return d && d->mount(path, read_only != 0) ? 0 : -1;
}

void a3_hd_eject(int unit)
{
    A3Card *c = hd_card();
    A3AtaDisk *d = c ? c->hard_disk(unit) : nullptr;
    if (d) d->unmount();
}

const char *a3_hd_name(int unit)
{
    A3Card *c = hd_card();
    A3AtaDisk *d = c ? c->hard_disk(unit) : nullptr;
    if (!d || !d->mounted()) return nullptr;
    return d->path().c_str();
}

void a3_slots_flush(void)
{
    for (int i = 1; i <= 4; i++)
        if (m.slots[i]) m.slots[i]->flush();
}

/* ----------------------------------------------------------------- sound */

void a3_audio_rate(int hz) { if (hz > 0) m.audio_hz = hz; }

int a3_audio_read(int16_t *buf, int max)
{
    int n = 0;
    int size = (int)(sizeof(m.audio_buf) / sizeof(m.audio_buf[0]));
    while (n < max && m.audio_tail != m.audio_head) {
        buf[n++] = m.audio_buf[m.audio_tail];
        m.audio_tail = (m.audio_tail + 1) % size;
    }
    return n;
}

/* ----------------------------------------------------------- saved states */

/* The file: a header (magic, version, the memory size and the cards in
   slots 1-4), then each part of the machine in turn (a3state.h). */
static const char STATE_MAGIC[8] = {'B', 'M', 'A', '3', 'S', 'T', 'A', 'T'};
static const uint32_t STATE_VERSION = 1;

struct StateHeader {
    char magic[8];
    uint32_t version;
    uint32_t ram_size;
    char cards[5][16];
};

static void via_state(StateFile &s, Via6522 &v)
{
    s.tag("VIA ");
    s.v(v.in_a); s.v(v.in_b);
    s.v(v.ora); s.v(v.orb); s.v(v.ddra); s.v(v.ddrb);
    s.v(v.acr); s.v(v.pcr); s.v(v.ifr); s.v(v.ier); s.v(v.sr);
    s.v(v.t1); s.v(v.t1_latch); s.v(v.t2); s.v(v.t2_latch_lo);
    s.b(v.t1_armed); s.b(v.t1_reload); s.b(v.t2_armed); s.b(v.pb7);
    s.b(v.ca1); s.b(v.ca2); s.b(v.cb1); s.b(v.cb2); s.b(v.last_irq);
    s.v(v.sr_bits); s.v(v.sr_wait);
}

static void machine_state(StateFile &s)
{
    s.tag("CLK ");
    s.v(m.clock.cycles); s.v(m.clock.time); s.v(m.clock.frame_pos);
    s.b(m.clock.slow); s.b(m.clock.video);

    s.tag("CPU ");
    cpu_state &c = m.cpu;
    s.v(c.full_pc); s.v(c.full_db); s.v(c.sp);
    s.v(c.a); s.v(c.x); s.v(c.y); s.v(c.d); s.v(c.p);
    STATE_BIT(s, c.E);
    s.b(c.clock_stopped); s.v(c.halt); s.b(c.irq_asserted); s.v(c.irq_pipe);
    s.v(c.reset_asserted); s.b(c._reset_pending); s.b(c.nmi_pending); s.b(c.rdy);

    s.tag("RAM ");
    s.io(m.ram, m.ram_size);

    via_state(s, m.via[0]);
    via_state(s, m.via[1]);

    s.tag("MACH");
    s.v(m.flags);
    s.v(m.via_0_a); s.v(m.via_0_b); s.v(m.via_1_a); s.v(m.via_1_b);
    s.v(m.zpa); s.b(m.sync); s.v(m.indir_bank);
    s.v(m.char_mem);
    s.b(m.irq_line); s.b(m.acia_irq); s.b(m.reset_latch); s.b(m.nmi_latch);
    /* the keyboard: the last key and its strobe (the keys held now are
       the front end's) */
    s.v(m.transchar); s.v(m.strobe);
    /* sound */
    s.v(m.bell_state); s.v(m.c040_time); s.v(m.c040_next);
    s.v(m.audio_last); s.v(m.audio_acc_units); s.v(m.audio_acc_level); s.v(m.dc);
    /* video */
    s.b(m.charwrt); s.v(m.smoothscr); s.v(m.va); s.v(m.vb); s.v(m.vc);
    s.b(m.in_vblank);
    s.v(m.screen);
    /* paddles (the joystick's position is the front end's) */
    s.v(m.analog_sel); s.b(m.ramp_active); s.b(m.pdl_running);
    s.v(m.pdl_charge); s.v(m.pdl_last);
    s.v(m.rtc_regs); s.v(m.rtc_ms); s.v(m.rtc_next); s.v(m.rtc_prev); s.b(m.rtc_cmp);
    s.v(m.cnxx_slot); s.v(m.irq_mask); s.v(m.dma_mask);
    s.v(m.via_last);
    s.v(m.pb6_line); s.v(m.render_y);

    m.acia.state(s);
    m.disk.state(s);
    s.tag("SLOT");
    for (int i = 1; i <= 4; i++)
        if (m.slots[i]) m.slots[i]->state(s);
    s.tag("END ");
}

static void state_header(StateHeader &h)
{
    memset(&h, 0, sizeof h);
    memcpy(h.magic, STATE_MAGIC, sizeof h.magic);
    h.version = STATE_VERSION;
    h.ram_size = m.ram_size;
    for (int i = 1; i <= 4; i++)
        if (m.slots[i]) snprintf(h.cards[i], sizeof h.cards[i], "%s", m.slots[i]->name());
}

static bool read_header(FILE *f, StateHeader &h)
{
    if (fread(&h, 1, sizeof h, f) != sizeof h) return false;
    if (memcmp(h.magic, STATE_MAGIC, sizeof h.magic) || h.version != STATE_VERSION) return false;
    if (h.ram_size != 128 * 1024 && h.ram_size != 256 * 1024 && h.ram_size != 512 * 1024)
        return false;
    for (int i = 0; i <= 4; i++) h.cards[i][15] = '\0';
    return true;
}

int a3_state_save(const char *path)
{
    if (!m.core || !m.ram) return -1;
    /* the disks' changes go to their images first: the state has their
       paths */
    for (auto &d : m.disk.drives) d.flush();
    a3_slots_flush();
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    StateHeader h;
    state_header(h);
    StateFile s;
    s.f = f;
    s.io(&h, sizeof h);
    machine_state(s);
    if (fclose(f) != 0) s.ok = false;
    return s.ok ? 0 : -1;
}

int a3_state_info(const char *path, int *ram_kb, char cards[5][16])
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    StateHeader h;
    bool ok = read_header(f, h);
    fclose(f);
    if (!ok) return -1;
    if (ram_kb) *ram_kb = (int)(h.ram_size / 1024);
    if (cards)
        for (int i = 0; i <= 4; i++) memcpy(cards[i], h.cards[i], 16);
    return 0;
}

int a3_state_load(const char *path)
{
    if (!m.core) return -1;
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    StateHeader h, now;
    if (!read_header(f, h)) {
        fclose(f);
        return -1;
    }
    state_header(now);
    if (memcmp(h.cards, now.cards, sizeof h.cards)) {
        fclose(f);
        return -2;
    }
    /* the changes made to the disks since go to their images */
    for (auto &d : m.disk.drives) d.flush();
    a3_slots_flush();
    if (m.ram_size != h.ram_size) {
        free(m.ram);
        m.ram_size = m.next_ram_size = h.ram_size;
        m.ram = (uint8_t *)malloc(m.ram_size);
    }
    StateFile s;
    s.f = f;
    s.loading = true;   /* (after the header) */
    machine_state(s);
    fclose(f);

    memset(m.keys_down, 0, sizeof(m.keys_down));
    m.anykeydown = false;
    m.last_b = -1;
    m.repeat_at = 0;
    m.audio_head = m.audio_tail = 0;
    if (!s.ok) {
        fprintf(stderr, "BMApple3: %s is damaged: the Apple III starts afresh\n", path);
        a3_power_on();
        return -3;
    }
    update_memory();
    update_irq();
    return 0;
}

/* ------------------------------------------------------------- debugging */

uint8_t a3_peek(uint32_t off) { return m.ram ? m.ram[off % m.ram_size] : 0; }
uint16_t a3_pc(void) { return m.cpu.pc; }
void a3_trace(int on) { m.trace = on != 0; }

void a3_debug_dump(void)
{
    for (int i = 0; i < 2; i++)
        fprintf(stderr, "via%d: ora %02X ddra %02X orb %02X ddrb %02X acr %02X pcr %02X ifr %02X ier %02X t1 %04X/%04X t2 %04X\n",
                i, m.via[i].ora, m.via[i].ddra, m.via[i].orb, m.via[i].ddrb, m.via[i].acr, m.via[i].pcr,
                m.via[i].ifr, m.via[i].ier, m.via[i].t1, m.via[i].t1_latch, m.via[i].t2);
    fprintf(stderr, "env %02X zp %02X bank %02X irq %d I %d pc %04X strobe %02X trans %02X\n",
            m.via_0_a, m.via_0_b, m.via_1_a, m.irq_line, m.cpu.I, m.cpu.pc, m.strobe, m.transchar);
}

/* ---------------------------------------------------------------- serial */

int a3_serial_take(uint8_t *buf, int max) { return m.acia.take_output(buf, max); }
int a3_serial_give(const uint8_t *buf, int n) { return m.acia.give_input(buf, n); }
int a3_serial_room(void) { return m.acia.input_room(); }
void a3_serial_idle_hook(void (*hook)(void)) { m.acia.idle_hook = hook; }

