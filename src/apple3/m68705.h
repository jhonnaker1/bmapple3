/*
 * BMApple3 - Motorola's MC68705P3 microcontroller (an HMOS 6805 with 112
 * bytes of RAM, 1.8K of EPROM, three ports and a timer), for the Apple II
 * Mouse Card.
 *
 * Copyright (C) 2026 jhonnaker1. GNU General Public License version 3 or
 * later (see LICENSE). Behaviour follows MAME's m6805 and m68705 devices
 * (src/devices/cpu/m6805, BSD-3-Clause, Aaron Giles, Vas Crabb and
 * others): its instruction set, cycle counts, ports and timer; written
 * fresh. The bootstrap ROM and EPROM programming are left out.
 */
#pragma once

#include <cstdint>

class StateFile;

class M68705P3 {
public:
    /* the ports: called when an output changes (port A is open drain:
       its pins as they are pulled), and to read the pins of port A and B */
    void *ctx = nullptr;
    void (*port_w)(void *ctx, int port, uint8_t data) = nullptr;
    uint8_t (*port_r)(void *ctx, int port) = nullptr;

    explicit M68705P3(const uint8_t eprom[0x800]);
    void reset();
    /* port C's pins, driven from outside */
    void port_c_input(uint8_t data) { input[2] = data & 0x0f; }
    /* runs to TARGET cycles (of the chip's clock / 4) */
    void run_to(uint64_t target);
    uint64_t cycles = 0;
    void state(StateFile &s);

private:
    uint8_t rom[0x800];
    uint8_t ram[0x80];   /* 0x10-0x7f */
    uint16_t pc = 0;
    uint8_t sp = 0x7f, a = 0, x = 0, cc = 0;
    uint8_t latch[3] = {0xff, 0xff, 0xff}, ddr[3] = {0, 0, 0}, input[3] = {0xff, 0xff, 0xff};
    /* the timer */
    uint8_t tdr = 0xff, tcr = 0x7f, prescale = 0x7f;
    unsigned divisor = 7, source = 0;

    uint8_t rd(uint16_t addr);
    void wr(uint16_t addr, uint8_t data);
    uint8_t fetch() { return rd(pc++); }
    void push(uint8_t v);
    uint8_t pull();
    uint8_t port_read(int n);
    void port_out(int n);
    void tcr_w(uint8_t data);
    void timer_update(unsigned count);
    void step();
};
