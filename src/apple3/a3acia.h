/*
 * BMApple3 - the Apple III's 6551 ACIA (its built-in serial port).
 *
 * Behaviour from MAME's mos6551_device (src/devices/machine/mos6551.cpp,
 * BSD-3-Clause, smf) and the data sheet, at the byte level: a byte goes
 * out (into a buffer the front end empties) or comes in (from one it
 * fills) a whole frame's time apart, at the baud rate set. As MAME has it
 * on the Apple III, CTS, DCD and DSR are on (low).
 *
 * Copyright (C) 2026 jhonnaker1. GNU General Public License version 3 or later.
 */
#pragma once

#include <cstdint>

class StateFile;

class A3Acia {
public:
    /* the time base: 28.636 MHz units (NClock.hpp) */
    void reset(uint64_t now);
    uint8_t read(int reg, uint64_t now);
    void write(int reg, uint8_t data, uint64_t now);
    void step(uint64_t now);           /* moves bytes in and out */
    bool irq() const { return irq_state != 0; }
    void state(StateFile &s);

    /* the front end's side */
    int take_output(uint8_t *buf, int max);   /* bytes the Apple III sent */
    int give_input(const uint8_t *buf, int n);   /* bytes for it; returns how many fit */
    int input_room() const;
    bool input_empty() const { return in_head == in_tail; }
    /* called when the Apple III reads the status with nothing received:
       the front end can move bytes now, and wait a little in real time */
    void (*idle_hook)(void) = nullptr;

private:
    enum { SR_PE = 0x01, SR_FE = 0x02, SR_OVR = 0x04, SR_RDRF = 0x08, SR_TDRE = 0x10,
           SR_DCD = 0x20, SR_DSR = 0x40, SR_IRQ = 0x80 };
    enum { IRQ_RDRF = 1, IRQ_TDRE = 2 };

    uint8_t status = SR_TDRE, command = 0, control = 0, tdr = 0, rdr = 0;
    int irq_state = 0;
    bool tx_busy = false;
    uint8_t tx_shift = 0;
    uint64_t tx_done = 0, rx_next = 0, tx_load_at = 0;

    static constexpr int FIFO = 4096;
    uint8_t out[FIFO], in[FIFO];
    int out_head = 0, out_tail = 0, in_head = 0, in_tail = 0;

    uint64_t frame_units() const;
    uint64_t bit_units() const;
    bool rx_irq_enabled() const { return !(command & 0x02) && (command & 0x01); }
    bool tx_irq_enabled() const { return ((command >> 2) & 3) == 1 && (command & 0x01); }
    void load_shifter(uint64_t now);
};
