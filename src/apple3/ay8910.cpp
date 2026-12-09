/*
 * BMApple3 - General Instrument's AY-3-8910 / 8913 sound chip.
 *
 * Copyright (C) 2026 jhonnaker1. GNU General Public License version 3 or
 * later (see LICENSE). See ay8910.h.
 */
#include "ay8910.h"
#include "a3state.h"

/* the 16 volumes, logarithmic, as measured on an AY-3-8910 (a full
   channel is 32767) */
static const int32_t volumes[16] = {
    0, 327, 473, 690, 1006, 1493, 2113, 3518,
    4148, 6717, 9575, 12217, 16139, 20818, 26396, 32767
};

void Ay8910::reset()
{
    for (auto &r : regs) r = 0;
    addr = 0;
    for (int i = 0; i < 3; i++) { tone_count[i] = 0; tone_out[i] = false; }
    noise_count = 0;
    rng = 1;
    env_count = 0;
    env_shape();
}

uint32_t Ay8910::tone_period(int ch) const
{
    uint32_t p = regs[ch * 2] | ((regs[ch * 2 + 1] & 0x0f) << 8);
    return p ? p : 1;
}

void Ay8910::env_shape()
{
    uint8_t shape = regs[13] & 0x0f;
    env_attack = (shape & 4) ? 0x0f : 0x00;
    if (!(shape & 8)) {
        /* "continue" off: one ramp, then held at 0 (MAME's trick: hold,
           with alternate set to the attack) */
        env_hold = true;
        env_alternate = env_attack != 0;
    } else {
        env_hold = (shape & 1) != 0;
        env_alternate = (shape & 2) != 0;
    }
    env_step = 15;
    env_holding = false;
    env_count = 0;
}

void Ay8910::data_w(uint8_t d)
{
    static const uint8_t masks[16] = {0xff, 0x0f, 0xff, 0x0f, 0xff, 0x0f, 0x1f, 0xff,
                                      0x1f, 0x1f, 0x1f, 0xff, 0xff, 0x0f, 0xff, 0xff};
    regs[addr] = d & masks[addr];
    if (addr == 13) env_shape();
}

uint8_t Ay8910::data_r() const
{
    /* the I/O ports (14, 15) aren't wired on the Mockingboard: inputs, pulled up */
    if (addr >= 14 && !(regs[7] & (addr == 14 ? 0x40 : 0x80))) return 0xff;
    return regs[addr];
}

int32_t Ay8910::level() const
{
    int env_vol = env_step ^ env_attack;
    bool noise_out = (rng & 1) != 0;
    int32_t out = 0;
    for (int ch = 0; ch < 3; ch++) {
        bool tone_off = (regs[7] >> ch) & 1, noise_off = (regs[7] >> (ch + 3)) & 1;
        if ((tone_out[ch] || tone_off) && (noise_out || noise_off)) {
            uint8_t a = regs[8 + ch];
            out += volumes[(a & 0x10) ? env_vol : (a & 0x0f)];
        }
    }
    return out;
}

int32_t Ay8910::run(uint32_t steps)
{
    if (!steps) return level();
    int64_t acc = 0;
    uint32_t left = steps;
    while (left) {
        /* to the next change: a tone's half period, the noise's step (at
           half the rate) or the envelope's (16 * its period clocks) */
        uint32_t d = left;
        for (int ch = 0; ch < 3; ch++) {
            uint32_t p = tone_period(ch);
            uint32_t r = tone_count[ch] < p ? p - tone_count[ch] : 1;
            if (r < d) d = r;
        }
        uint32_t np = noise_period() * 2;
        uint32_t nr = noise_count < np ? np - noise_count : 1;
        if (nr < d) d = nr;
        uint32_t ep = env_period() * 2;
        uint32_t er = env_count < ep ? ep - env_count : 1;
        if (!env_holding && er < d) d = er;

        acc += (int64_t)level() * d;
        left -= d;

        for (int ch = 0; ch < 3; ch++) {
            tone_count[ch] += d;
            if (tone_count[ch] >= tone_period(ch)) {
                tone_count[ch] = 0;
                tone_out[ch] = !tone_out[ch];
            }
        }
        noise_count += d;
        if (noise_count >= np) {
            noise_count = 0;
            /* the 17-bit shift register */
            rng = (rng >> 1) | (((rng ^ (rng >> 3)) & 1) << 16);
        }
        if (!env_holding) {
            env_count += d;
            if (env_count >= ep) {
                env_count = 0;
                env_step--;
                if (env_step < 0) {
                    if (env_hold) {
                        if (env_alternate) env_attack ^= 0x0f;
                        env_holding = true;
                        env_step = 0;
                    } else {
                        if (env_alternate) env_attack ^= 0x0f;
                        env_step = 15;
                    }
                }
            }
        }
    }
    return (int32_t)(acc / steps);
}

void Ay8910::state(StateFile &s)
{
    s.tag("AY  ");
    s.v(regs); s.v(addr); s.v(tone_count);
    for (auto &t : tone_out) s.b(t);
    s.v(noise_count); s.v(rng); s.v(env_count); s.v(env_step); s.v(env_attack);
    s.b(env_hold); s.b(env_alternate); s.b(env_holding);
    if (s.loading) {
        addr &= 0x0f;
        if (env_step < 0 || env_step > 15) { env_step = 15; s.ok = false; }
    }
}
