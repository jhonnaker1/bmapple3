/*
 * BMApple3: stand-in for GSSquared's NClock.hpp.
 *
 * GSSquared's 6502 core calls clock->incr_cycles() once per bus cycle. On the
 * Apple III a cycle is not a fixed length of time: the CPU runs at ~1.9 MHz,
 * or at 1.02 MHz when the environment register asks for it, and in 2 MHz
 * mode with video on it drops to 1 MHz while the beam draws a visible line
 * (MAME's apple3 does the same). So the clock keeps two counts: CPU cycles,
 * and real time in units of 1/28.636 MHz (half a 14M dot clock).
 *
 * Hardware-documented timing (optional, "timing=documented"), from Apple's Level 2
 * Service Reference Manual (1982): schematic 050-0039-H sheet 10 and the
 * timing PROM 342-0046's equations. Each microsecond (a C1M period, 28 units)
 * has two half slots of 14 units. The 6502 always gets the first; it gets the
 * second, the video's, only in 2 MHz mode, when the access is not to FSPACE
 * (the VIAs, the ACIA and the clock chip, which are synchronised to the 1 MHz
 * clock) and not a RAM access while DSPLY is on. DSPLY is (SCRN and not
 * blanking) or RFSH (memory refresh), latched a state late, both from the
 * video scan ROM 341-0030, whose logic equations (from Patrick Schaefer's 2014
 * PROM dumps, bitsavers apple_III/firmware) are in g9(). The 6502 core makes
 * a cycle's bus access before incr_cycles(), so the memory handlers set
 * `access` for the cycle that incr_cycles() then charges.
 */
#pragma once
#include <cstdint>

namespace a3time {
static constexpr uint32_t UNITS_PER_SLOW_CYCLE = 28;   /* 14.318 MHz / 14 -> 1.0227 MHz */
static constexpr uint32_t UNITS_PER_FAST_CYCLE = 15;   /* -> 1.909 MHz (MAME: 1.905 MHz) */
static constexpr uint32_t UNITS_PER_SLOT = 14;         /* half a C1M period */
static constexpr uint32_t UNITS_PER_LINE = 910 * 2;    /* 910 dots of 14M */
static constexpr uint32_t UNITS_ACTIVE = 560 * 2;      /* visible part of a line */
static constexpr uint32_t LINES = 262;
static constexpr uint32_t STATES = 65;                 /* C1M periods in a line */
static constexpr uint32_t UNITS_PER_FRAME = UNITS_PER_LINE * LINES;
static constexpr uint64_t UNITS_PER_SECOND = 28636362;
}

enum A3Access : uint8_t { A3_ACC_RAM, A3_ACC_OTHER, A3_ACC_FSPACE };

class NClock {
public:
    uint64_t cycles = 0;   /* CPU cycles */
    uint64_t time = 0;     /* 28.636 MHz units */
    uint32_t frame_pos = 0;/* time % UNITS_PER_FRAME */
    bool slow = false;     /* environment register bit 7 */
    bool video = false;    /* environment register bit 5 */
    bool documented = false;   /* hardware-documented timing */
    A3Access access = A3_ACC_RAM;   /* the current cycle's bus access */
    bool rdy_hold = false; /* RDY low for the next cycle: it is run twice */

    /* DSPLY for each line (0 = the first visible) and state: bit 0 with the
       screen off, bit 1 with it on */
    uint8_t dsply[a3time::LINES][a3time::STATES];

    NClock() { dsply_init(); }

    inline void incr_cycles() {
        uint32_t cost;
        if (documented) {
            cost = documented_cost();
            if (rdy_hold) {
                /* RDY low: the 6502 repeats the cycle, which waits for
                   the video as any other would */
                uint32_t pos = frame_pos;
                frame_pos += cost;
                if (frame_pos >= a3time::UNITS_PER_FRAME) frame_pos -= a3time::UNITS_PER_FRAME;
                cost += documented_cost();
                frame_pos = pos;
                rdy_hold = false;
            }
        } else {
            cost = a3time::UNITS_PER_FAST_CYCLE;
            if (slow) {
                cost = a3time::UNITS_PER_SLOW_CYCLE;
            } else if (video) {
                uint32_t line = frame_pos / a3time::UNITS_PER_LINE;
                if (line < 192 && (frame_pos - line * a3time::UNITS_PER_LINE) < a3time::UNITS_ACTIVE)
                    cost = a3time::UNITS_PER_SLOW_CYCLE;
            }
        }
        access = A3_ACC_RAM;
        cycles++;
        time += cost;
        frame_pos += cost;
        if (frame_pos >= a3time::UNITS_PER_FRAME) frame_pos -= a3time::UNITS_PER_FRAME;
    }
    inline uint64_t get_cycles() { return cycles; }

private:
    /* one cycle by the half-slot rule */
    inline uint32_t documented_cost() const {
        uint32_t into = frame_pos % a3time::UNITS_PER_SLOW_CYCLE;   /* within the C1M period */
        if (access == A3_ACC_FSPACE)   /* waits for the next C1M period, then takes all of it */
            return (into ? a3time::UNITS_PER_SLOW_CYCLE - into : 0) + a3time::UNITS_PER_SLOW_CYCLE;
        if (into < a3time::UNITS_PER_SLOT)
            return a3time::UNITS_PER_SLOT;
        bool wait = slow;
        if (!wait && access == A3_ACC_RAM) {
            uint32_t line = frame_pos / a3time::UNITS_PER_LINE;
            uint32_t state = (frame_pos - line * a3time::UNITS_PER_LINE) / a3time::UNITS_PER_SLOW_CYCLE;
            wait = (dsply[line][state] >> (video ? 1 : 0)) & 1;
        }
        /* the video's half: wait for the next first half */
        return wait ? 2 * a3time::UNITS_PER_SLOT : a3time::UNITS_PER_SLOT;
    }

    /* ROM 341-0030's -RBL (not blanking) and RRFSH, for vertical count V
       (250..511) and horizontal count H (64..127) */
    static void g9(uint32_t v, uint32_t h, bool &show, bool &rfsh) {
        auto b = [](uint32_t x, int i) -> bool { return (x >> i) & 1u; };
        bool VA = b(v, 0), VB = b(v, 1), VC = b(v, 2), V0 = b(v, 3), V1 = b(v, 4);
        bool VBL = b(v, 6) && b(v, 7);
        bool H2 = b(h, 2), H3 = b(h, 3), H4 = b(h, 4), H5 = b(h, 5);
        bool nH2 = !H2, nH3 = !H3, nH4 = !H4, nH5 = !H5, nVA = !VA, nVB = !VB, nVC = !VC,
             nV0 = !V0, nV1 = !V1, nVBL = !VBL;
        show = (nH5 && nVBL) || (nH3 && nH4 && nVBL);
        rfsh = (nH2 && nH3 && nH4 && nVA && nVB && nVC)
            || (H2 && nH3 && nH4 && VA && nVB && nVC)
            || (nH2 && H3 && nH4 && nVA && VB && nVC)
            || (H2 && H3 && nH4 && VA && VB && nVC)
            || (nH2 && nH3 && H4 && nVA && nVB && VC)
            || (H2 && nH3 && H4 && VA && nVB && VC && nVBL)
            || (nH2 && H3 && H4 && nVA && VB && VC)
            || (H2 && H3 && H4 && VA && VB && VC)
            || (nH3 && nH4 && nH5 && VA && nVB && nVC && nV0 && nV1 && VBL)
            || (H2 && nH3 && H4 && VA && nVB && VC && nV1)
            || (H2 && H3 && H4 && H5 && VA && nVB && nVC && V0 && nV1 && VBL)
            || (nH2 && nH4 && nH5 && nVA && VB && nVC && V0 && nV1 && VBL)
            || (nH3 && nH4 && nH5 && VA && VB && nVC && V0 && nV1 && VBL)
            || (H2 && nH4 && nH5 && VA && VB && nVC && V0 && nV1 && VBL)
            || (H2 && H3 && H5 && VA && VB && nVC && nV0 && V1 && VBL)
            || (nH2 && nH3 && nH5 && nVA && nVB && VC && nV0 && V1 && VBL)
            || (nH3 && nH4 && nH5 && VA && nVB && VC && nV0 && V1 && VBL)
            || (H2 && nH3 && nH5 && VA && nVB && VC && nV0 && V1 && VBL)
            || (H2 && nH3 && H4 && VA && nVB && VC && nV0)
            || (H2 && nH3 && H4 && VA && nVB && VC && V0)
            || (H2 && H4 && H5 && VA && nVB && VC && V0 && V1 && VBL)
            || (nH2 && nH3 && nH4 && nH5 && VB && VC && V0 && V1 && VBL)
            || (nH3 && nH4 && nH5 && VA && VB && VC && V0 && V1 && VBL);
    }

    void dsply_init() {
        for (uint32_t line = 0; line < a3time::LINES; line++) {
            /* line 0 is vertical count 256; the six after 511 are 250..255 */
            uint32_t v = line < 256 ? 256 + line : 250 + (line - 256);
            bool show = false, rfsh = false;   /* the line's 65th state: blank */
            for (uint32_t s = 0; s < a3time::STATES; s++) {
                /* G10 latches G9's outputs on C1M, so DSPLY lags a state */
                dsply[line][s] = (uint8_t)((rfsh ? 1 : 0) | ((rfsh || show) ? 2 : 0));
                if (s < 64) g9(v, 64 + s, show, rfsh);
            }
        }
    }
};
