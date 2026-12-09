/*
 * BMApple3 - General Instrument's AY-3-8910 / 8913 sound chip, for the
 * Mockingboard: three square-wave tones, a noise generator and an
 * envelope, each channel at one of 16 volumes.
 *
 * Copyright (C) 2026 jhonnaker1. GNU General Public License version 3 or
 * later (see LICENSE). Behaviour follows MAME's ay8910 device
 * (src/devices/sound/ay8910.cpp, BSD-3-Clause, Couriersud and others) and
 * the data sheet; written fresh. It is stepped by the chip's clock / 8,
 * skipping from one change of its output to the next, and gives the
 * average of its output over each stretch it is run.
 */
#pragma once

#include <cstdint>

class StateFile;

class Ay8910 {
public:
    void reset();
    void address_w(uint8_t a) { addr = a & 0x0f; }
    void data_w(uint8_t d);
    uint8_t data_r() const;
    /* runs STEPS steps (of the chip's clock / 8); returns the average
       output over them, 0 to 3 * 32767 */
    int32_t run(uint32_t steps);
    int32_t level() const;
    void state(StateFile &s);

private:
    uint8_t regs[16] = {};
    uint8_t addr = 0;
    uint32_t tone_count[3] = {0, 0, 0};
    bool tone_out[3] = {false, false, false};
    uint32_t noise_count = 0;
    uint32_t rng = 1;
    uint32_t env_count = 0;
    int env_step = 15;
    uint8_t env_attack = 0;
    bool env_hold = false, env_alternate = false, env_holding = false;

    uint32_t tone_period(int ch) const;
    uint32_t noise_period() const { uint32_t p = regs[6] & 0x1f; return p ? p : 1; }
    uint32_t env_period() const { uint32_t p = regs[11] | (regs[12] << 8); return p ? p : 1; }
    void env_shape();
};
