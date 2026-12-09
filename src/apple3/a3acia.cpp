/*
 * BMApple3 - the 6551 ACIA. See a3acia.h.
 *
 * Copyright (C) 2026 jhonnaker1. GNU General Public License version 3 or later.
 */
#include "a3acia.h"
#include "NClock.hpp"
#include "a3state.h"

/* control bits 0-3: the baud rate from the 1.8432 MHz crystal; 0 is the
   external 16x clock, which the Apple III doesn't have wired: taken as
   115200 so a fast link (ADTPro) can't stall */
static const uint32_t bauds[16] = {
    115200, 50, 75, 110, 135, 150, 300, 600, 1200, 1800, 2400, 3600, 4800, 7200, 9600, 19200
};

uint64_t A3Acia::bit_units() const
{
    return a3time::UNITS_PER_SECOND / bauds[control & 15];
}

uint64_t A3Acia::frame_units() const
{
    int bits = 1 + (8 - ((control >> 5) & 3)) + ((command & 0x20) ? 1 : 0) +
               ((control & 0x80) ? 2 : 1);
    return a3time::UNITS_PER_SECOND * (uint64_t)bits / bauds[control & 15];
}

void A3Acia::reset(uint64_t now)
{
    status = SR_TDRE;
    command = 0;
    control = 0;
    irq_state = 0;
    tx_busy = false;
    rx_next = now;
}

void A3Acia::load_shifter(uint64_t now)
{
    /* the transmit data register goes to the shift register: TDRE again */
    tx_shift = tdr;
    tx_busy = true;
    tx_done = now + frame_units();
    status |= SR_TDRE;
    if (tx_irq_enabled()) irq_state |= IRQ_TDRE;
}

void A3Acia::step(uint64_t now)
{
    if (tx_busy && now >= tx_done) {
        int next = (out_head + 1) % FIFO;
        if (next != out_tail) {     /* full: the byte is lost */
            out[out_head] = tx_shift;
            out_head = next;
        }
        tx_busy = false;
    }
    /* the transmit data register goes to the shift register at the next
       bit clock (a driver may enable the TDRE interrupt just after writing) */
    if (!tx_busy && !(status & SR_TDRE) && ((command >> 2) & 3) != 0 && now >= tx_load_at)
        load_shifter(now);
    if (in_tail != in_head && now >= rx_next) {
        if (status & SR_RDRF) status |= SR_OVR;
        rdr = in[in_tail];
        in_tail = (in_tail + 1) % FIFO;
        status |= SR_RDRF;
        if (rx_irq_enabled()) irq_state |= IRQ_RDRF;
        rx_next = now + frame_units();
    }
}

uint8_t A3Acia::read(int reg, uint64_t now)
{
    step(now);
    switch (reg & 3) {
    case 0:
        status &= ~(SR_PE | SR_FE | SR_OVR | SR_RDRF);
        return rdr;
    case 1: {
        if (idle_hook && !(status & SR_RDRF) && input_empty()) {
            idle_hook();
            step(now);
        }
        uint8_t s = status | (irq_state ? SR_IRQ : 0);
        irq_state = 0;
        return s;
    }
    case 2: return command;
    default: return control;
    }
}

void A3Acia::write(int reg, uint8_t data, uint64_t now)
{
    step(now);
    switch (reg & 3) {
    case 0:
        tdr = data;
        status &= ~SR_TDRE;
        tx_load_at = now + bit_units();
        break;
    case 1:   /* programmed reset */
        status &= ~SR_OVR;
        command &= ~0x1f;
        irq_state = 0;
        break;
    case 2:
        command = data;
        if (!rx_irq_enabled()) irq_state &= ~IRQ_RDRF;
        if (!tx_irq_enabled()) irq_state &= ~IRQ_TDRE;
        break;
    default:
        control = data;
        break;
    }
}

int A3Acia::take_output(uint8_t *buf, int max)
{
    int n = 0;
    while (n < max && out_tail != out_head) {
        buf[n++] = out[out_tail];
        out_tail = (out_tail + 1) % FIFO;
    }
    return n;
}

int A3Acia::input_room() const
{
    return FIFO - 1 - ((in_head - in_tail + FIFO) % FIFO);
}

int A3Acia::give_input(const uint8_t *buf, int n)
{
    int k = 0;
    while (k < n) {
        int next = (in_head + 1) % FIFO;
        if (next == in_tail) break;
        in[in_head] = buf[k++];
        in_head = next;
    }
    return k;
}

void A3Acia::state(StateFile &s)
{
    s.tag("ACIA");
    s.v(status); s.v(command); s.v(control); s.v(tdr); s.v(rdr);
    s.v(irq_state); s.b(tx_busy); s.v(tx_shift);
    s.v(tx_done); s.v(rx_next); s.v(tx_load_at);
    s.v(out); s.v(in);
    s.v(out_head); s.v(out_tail); s.v(in_head); s.v(in_tail);
    if (s.loading && (out_head < 0 || out_head >= FIFO || out_tail < 0 || out_tail >= FIFO ||
                      in_head < 0 || in_head >= FIFO || in_tail < 0 || in_tail >= FIFO)) {
        out_head = out_tail = in_head = in_tail = 0;
        s.ok = false;
    }
}
