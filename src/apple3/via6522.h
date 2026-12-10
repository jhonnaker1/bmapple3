/*
 * BMApple3 - a 6522 VIA, enough for the Apple III.
 *
 * Copyright (C) 2026 jhonnaker1. GNU General Public License version 3 or
 * later (see LICENSE). Behaviour follows MAME's via6522 device (BSD-3-Clause,
 * Peter Trauner, Mathis Rosenhauer, Nathan Woods) and the MOS/Rockwell data
 * sheet; written fresh for a cycle-stepped core.
 *
 * Timers count at the VIA's phi2 (on the Apple III 14.318 MHz / 14, whatever
 * the CPU speed), so the machine steps the VIA with tick(n).
 */
#pragma once

#include <cstdint>

class Via6522 {
public:
    enum { IFR_CA2 = 0x01, IFR_CA1 = 0x02, IFR_SR = 0x04, IFR_CB2 = 0x08,
           IFR_CB1 = 0x10, IFR_T2 = 0x20, IFR_T1 = 0x40, IFR_ANY = 0x80 };

    typedef void (*port_out_fn)(void *ctx, uint8_t value);
    typedef uint8_t (*port_in_fn)(void *ctx);
    typedef void (*irq_fn)(void *ctx, bool state);

    void *ctx = nullptr;
    port_out_fn out_a = nullptr, out_b = nullptr;
    port_in_fn in_a_hook = nullptr, in_b_hook = nullptr;  /* optional: live pin levels */
    irq_fn irq_changed = nullptr;

    uint8_t in_a = 0xff, in_b = 0xff;   /* pin levels for input bits */

    void reset();
    uint8_t read(int reg);
    uint8_t peek(int reg) const;
    void write(int reg, uint8_t data);
    void tick(uint32_t n);

    void write_ca1(bool state);
    void write_ca2(bool state);
    void write_cb1(bool state);
    void write_cb2(bool state);
    /* PB6 going low: counted by T2 in its pulse counting mode (ACR bit 5) */
    void pb6_falling();

    bool irq() const { return (ifr & ier & 0x7f) != 0; }

    /* state, public so the machine can save it */
    uint8_t ora = 0, orb = 0, ddra = 0, ddrb = 0;
    uint8_t acr = 0, pcr = 0, ifr = 0, ier = 0, sr = 0;
    uint16_t t1 = 0xffff, t1_latch = 0xffff, t2 = 0xffff;
    uint8_t t2_latch_lo = 0xff;
    bool t1_armed = false, t1_reload = false, t2_armed = false;
    bool pb7 = true;
    bool ca1 = false, ca2 = false, cb1 = false, cb2 = false;   /* as MAME: low */
    bool last_irq = false;
    /* the shift register: bits left to shift (0: idle), and cycles to the
       next shift */
    int sr_bits = 0;
    uint32_t sr_wait = 0;

private:
    uint8_t port_a_pins() const;
    uint8_t port_b_pins() const;
    void set_ifr(uint8_t bits);
    void clr_ifr(uint8_t bits);
    void update_irq();
    void output_a();
    void output_b();
    int sr_mode() const { return (acr >> 2) & 7; }
    /* off, or clocked by CB1 */
    bool sr_external() const { int m = sr_mode(); return m == 0 || m == 3 || m == 7; }
    void sr_start();
    void sr_shift();
    uint32_t sr_period() const;
};
