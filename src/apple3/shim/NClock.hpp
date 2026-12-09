/*
 * BMApple3: stand-in for GSSquared's NClock.hpp.
 *
 * GSSquared's 6502 core calls clock->incr_cycles() once per bus cycle. On the
 * Apple III a cycle is not a fixed length of time: the CPU runs at ~1.9 MHz,
 * or at 1.02 MHz when the environment register asks for it, and in 2 MHz
 * mode with video on it drops to 1 MHz while the beam draws a visible line
 * (MAME's apple3 does the same). So the clock keeps two counts: CPU cycles,
 * and real time in units of 1/28.636 MHz (half a 14M dot clock).
 */
#pragma once
#include <cstdint>

namespace a3time {
static constexpr uint32_t UNITS_PER_SLOW_CYCLE = 28;   /* 14.318 MHz / 14 -> 1.0227 MHz */
static constexpr uint32_t UNITS_PER_FAST_CYCLE = 15;   /* -> 1.909 MHz (MAME: 1.905 MHz) */
static constexpr uint32_t UNITS_PER_LINE = 910 * 2;    /* 910 dots of 14M */
static constexpr uint32_t UNITS_ACTIVE = 560 * 2;      /* visible part of a line */
static constexpr uint32_t LINES = 262;
static constexpr uint32_t UNITS_PER_FRAME = UNITS_PER_LINE * LINES;
static constexpr uint64_t UNITS_PER_SECOND = 28636362;
}

class NClock {
public:
    uint64_t cycles = 0;   /* CPU cycles */
    uint64_t time = 0;     /* 28.636 MHz units */
    uint32_t frame_pos = 0;/* time % UNITS_PER_FRAME */
    bool slow = false;     /* environment register bit 7 */
    bool video = false;    /* environment register bit 5 */

    inline void incr_cycles() {
        uint32_t cost = a3time::UNITS_PER_FAST_CYCLE;
        if (slow) {
            cost = a3time::UNITS_PER_SLOW_CYCLE;
        } else if (video) {
            uint32_t line = frame_pos / a3time::UNITS_PER_LINE;
            if (line < 192 && (frame_pos - line * a3time::UNITS_PER_LINE) < a3time::UNITS_ACTIVE)
                cost = a3time::UNITS_PER_SLOW_CYCLE;
        }
        cycles++;
        time += cost;
        frame_pos += cost;
        if (frame_pos >= a3time::UNITS_PER_FRAME) frame_pos -= a3time::UNITS_PER_FRAME;
    }
    inline uint64_t get_cycles() { return cycles; }
};
