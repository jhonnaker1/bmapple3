/*
 * BMApple3 - a 6522 VIA. See via6522.h.
 *
 * Copyright (C) 2026 jhonnaker1. GNU General Public License version 3 or later.
 */
#include "via6522.h"

void Via6522::reset()
{
    ora = orb = ddra = ddrb = 0;
    acr = pcr = ifr = ier = sr = 0;
    t1_armed = t1_reload = t2_armed = false;
    pb7 = true;
    update_irq();
    output_a();
    output_b();
}

uint8_t Via6522::port_a_pins() const
{
    uint8_t pins = in_a_hook ? in_a_hook(ctx) : in_a;
    return (pins & ~ddra) | (ora & ddra);
}

uint8_t Via6522::port_b_pins() const
{
    uint8_t pins = in_b_hook ? in_b_hook(ctx) : in_b;
    uint8_t v = (pins & ~ddrb) | (orb & ddrb);
    if (acr & 0x80)
        v = (v & 0x7f) | (pb7 ? 0x80 : 0);
    return v;
}

void Via6522::output_a()
{
    if (out_a) out_a(ctx, (ora & ddra) | ~ddra);
}

void Via6522::output_b()
{
    if (out_b) out_b(ctx, (orb & ddrb) | ~ddrb);
}

void Via6522::update_irq()
{
    bool now = irq();
    if (now) ifr |= IFR_ANY; else ifr &= ~IFR_ANY;
    if (now != last_irq) {
        last_irq = now;
        if (irq_changed) irq_changed(ctx, now);
    }
}

void Via6522::set_ifr(uint8_t bits) { ifr |= bits; update_irq(); }
void Via6522::clr_ifr(uint8_t bits) { ifr &= ~bits; update_irq(); }

uint8_t Via6522::peek(int reg) const
{
    switch (reg & 15) {
    case 0: return port_b_pins();
    case 1: case 15: return port_a_pins();
    case 2: return ddrb;
    case 3: return ddra;
    case 4: return t1 & 0xff;
    case 5: return t1 >> 8;
    case 6: return t1_latch & 0xff;
    case 7: return t1_latch >> 8;
    case 8: return t2 & 0xff;
    case 9: return t2 >> 8;
    case 10: return sr;
    case 11: return acr;
    case 12: return pcr;
    case 13: return ifr;
    default: return ier | 0x80;
    }
}

uint8_t Via6522::read(int reg)
{
    reg &= 15;
    uint8_t v = peek(reg);
    switch (reg) {
    case 0:
        /* CB2 is cleared too unless it is an "independent" input */
        clr_ifr(IFR_CB1 | (((pcr & 0xa0) == 0x20) ? 0 : IFR_CB2));
        break;
    case 1:
        clr_ifr(IFR_CA1 | (((pcr & 0x0a) == 0x02) ? 0 : IFR_CA2));
        break;
    case 4: clr_ifr(IFR_T1); break;
    case 8: clr_ifr(IFR_T2); break;
    case 10:
        clr_ifr(IFR_SR);
        sr_start();
        break;
    }
    return v;
}

void Via6522::write(int reg, uint8_t data)
{
    switch (reg & 15) {
    case 0:
        orb = data;
        output_b();
        clr_ifr(IFR_CB1 | (((pcr & 0xa0) == 0x20) ? 0 : IFR_CB2));
        break;
    case 1:
        ora = data;
        output_a();
        clr_ifr(IFR_CA1 | (((pcr & 0x0a) == 0x02) ? 0 : IFR_CA2));
        break;
    case 15:
        ora = data;
        output_a();
        break;
    case 2: ddrb = data; output_b(); break;
    case 3: ddra = data; output_a(); break;
    case 4: case 6:
        t1_latch = (t1_latch & 0xff00) | data;
        break;
    case 5:
        t1_latch = (t1_latch & 0x00ff) | (data << 8);
        t1 = t1_latch;
        t1_reload = false;
        t1_armed = true;
        if (acr & 0x80) pb7 = false;
        clr_ifr(IFR_T1);
        break;
    case 7:
        t1_latch = (t1_latch & 0x00ff) | (data << 8);
        clr_ifr(IFR_T1);
        break;
    case 8:
        t2_latch_lo = data;
        break;
    case 9:
        t2 = (data << 8) | t2_latch_lo;
        t2_armed = true;
        clr_ifr(IFR_T2);
        break;
    case 10:
        sr = data;
        clr_ifr(IFR_SR);
        sr_start();
        break;
    case 11:
    {
        bool was_external = sr_external();
        acr = data;
        if (sr_external() != was_external) sr_bits = 0;
        output_b();
    }
        break;
    case 12:
        pcr = data;
        break;
    case 13:
        clr_ifr(data & 0x7f);
        break;
    case 14:
        if (data & 0x80) ier |= data & 0x7f; else ier &= ~(data & 0x7f);
        update_irq();
        break;
    }
}

/* The shift register (ACR bits 2-4): 0 off; 1 in under T2, 2 in under
   phi2, 3 in under CB1; 4 out free-running at the T2 rate, 5 out under T2,
   6 out under phi2, 7 out under CB1. Reading or writing it starts eight
   shifts (endless in mode 4); after the eighth the SR flag is set. A bit
   takes two phi2 cycles, or two T2 periods (its low latch + 2). Shifting
   out rotates: bit 7 goes to CB2 and back in as bit 0. Shifting in takes
   CB2's level (on the E VIA, the vertical blank).

   Under CB1 (modes 3 and 7, and mode 0, which shifts in with no flag) it
   is MAME's: sr_bits counts CB1's edges down from 15 (16 if CB1 is low
   when the shifting starts); a bit goes in on an even count (CB1 rising)
   and out on an odd one (falling), and the flag is set at the count of 0
   going in, 1 going out. On the E VIA CB1 is the vertical blank, so eight
   bits take eight frames (the Confidence program's shift register check). */
uint32_t Via6522::sr_period() const
{
    switch (sr_mode()) {
    case 2: case 6: return 2;
    case 1: case 4: case 5: return 2u * ((uint32_t)t2_latch_lo + 2u);
    default: return 0;        /* CB1 clocks it: write_cb1 */
    }
}

void Via6522::sr_start()
{
    if (sr_external()) {
        sr_bits = (sr_mode() != 0 && !cb1) ? 16 : 15;
        return;
    }
    sr_bits = 8;
    sr_wait = sr_period();
}

void Via6522::sr_shift()
{
    int mode = sr_mode();
    if (mode >= 4) {
        uint8_t out = sr >> 7;
        sr = (uint8_t)((sr << 1) | out);
        cb2 = out != 0;
    } else {
        sr = (uint8_t)((sr << 1) | (cb2 ? 1 : 0));
    }
    if (mode == 4)
        return;               /* free-running: no end, no flag */
    if (--sr_bits == 0)
        set_ifr(IFR_SR);
}

void Via6522::tick(uint32_t n)
{
    if (sr_bits > 0 && sr_period() > 0) {
        uint32_t left = n;
        while (sr_bits > 0 && left >= sr_wait) {
            left -= sr_wait;
            sr_shift();
            sr_wait = sr_period();
        }
        if (sr_bits > 0) sr_wait -= left;
    }
    /* T2: one-shot, counting phi2 (or, with ACR bit 5, PB6's falling edges:
       pb6_falling); N .. 0, FFFF (interrupt) */
    if (!(acr & 0x20)) {
        uint32_t to_wrap = (uint32_t)t2 + 1;
        if (n >= to_wrap && t2_armed) {
            set_ifr(IFR_T2);
            t2_armed = false;
        }
        t2 = (uint16_t)(t2 - n);
    }
    while (n) {
        /* T1: N, N-1 .. 0, FFFF (interrupt), then N again when free-running */
        if (t1_reload) {
            t1 = t1_latch;
            t1_reload = false;
            n--;
        } else {
            uint32_t step = n;
            uint32_t to_wrap = (uint32_t)t1 + 1;   /* ticks until FFFF */
            if (step > to_wrap) step = to_wrap;
            t1 = (uint16_t)(t1 - step);
            n -= step;
            if (step == to_wrap) {
                if (t1_armed) {
                    set_ifr(IFR_T1);
                    if (acr & 0x80) pb7 = !pb7;
                }
                if (acr & 0x40) {
                    t1_reload = true;
                } else {
                    t1_armed = false;
                }
            }
        }
        if (!n) break;
    }
}

/* MAME's counter2_decrement: N .. 0, then FFFF with the interrupt (once
   until T2's high byte is written again) */
void Via6522::pb6_falling()
{
    if (!(acr & 0x20)) return;
    if (t2-- == 0 && t2_armed) {
        set_ifr(IFR_T2);
        t2_armed = false;
    }
}

void Via6522::write_ca1(bool state)
{
    if (state == ca1) return;
    ca1 = state;
    bool pos = pcr & 0x01;
    if (state == pos) set_ifr(IFR_CA1);
}

void Via6522::write_ca2(bool state)
{
    if (state == ca2) return;
    ca2 = state;
    if (pcr & 0x08) return;            /* CA2 is an output */
    bool pos = pcr & 0x04;
    if (state == pos) set_ifr(IFR_CA2);
}

void Via6522::write_cb1(bool state)
{
    if (state == cb1) return;
    cb1 = state;
    bool pos = pcr & 0x10;
    if (state == pos) set_ifr(IFR_CB1);
    /* the shift register under CB1, whatever PCR says (MAME's shift_in and
       shift_out) */
    int mode = sr_mode();
    if (mode == 7) {
        if (sr_bits & 1) {
            uint8_t out = sr >> 7;
            sr = (uint8_t)((sr << 1) | out);
            cb2 = out != 0;
            if (sr_bits == 1) set_ifr(IFR_SR);
        }
        sr_bits = (sr_bits - 1) & 15;
    } else if (mode == 3 || mode == 0) {
        if (!(sr_bits & 1)) {
            sr = (uint8_t)((sr << 1) | (cb2 ? 1 : 0));
            if (sr_bits == 0 && mode == 3) set_ifr(IFR_SR);
        }
        sr_bits = (sr_bits - 1) & 15;
    }
}

void Via6522::write_cb2(bool state)
{
    if (state == cb2) return;
    cb2 = state;
    if (pcr & 0x80) return;
    bool pos = pcr & 0x40;
    if (state == pos) set_ifr(IFR_CB2);
}
