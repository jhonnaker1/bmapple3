/*
 * BMApple3 - Motorola's MC68705P3 microcontroller.
 *
 * Copyright (C) 2026 jhonnaker1. GNU General Public License version 3 or
 * later (see LICENSE). See m68705.h.
 */
#include "m68705.h"
#include "a3state.h"

#include <cstring>

enum { CF = 0x01, ZF = 0x02, NF = 0x04, IF = 0x08, HF = 0x10 };

/* HMOS cycle counts (MAME's s_hmos_cycles; 4 for an illegal opcode) */
static const uint8_t cycle_table[256] = {
    10,10,10,10,10,10,10,10,10,10,10,10,10,10,10,10,
     7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
     4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
     6, 4, 4, 6, 6, 4, 6, 6, 6, 6, 6, 4, 6, 6, 4, 6,
     4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
     4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
     7, 4, 4, 7, 7, 4, 7, 7, 7, 7, 7, 4, 7, 7, 4, 7,
     6, 4, 4, 6, 6, 4, 6, 6, 6, 6, 6, 4, 6, 6, 4, 6,
     9, 6, 4,11, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
     4, 4, 4, 4, 4, 4, 4, 2, 2, 2, 2, 2, 2, 2, 4, 2,
     2, 2, 2, 2, 2, 2, 2, 4, 2, 2, 2, 2, 4, 8, 2, 4,
     4, 4, 4, 4, 4, 4, 4, 5, 4, 4, 4, 4, 3, 7, 4, 5,
     5, 5, 5, 5, 5, 5, 5, 6, 5, 5, 5, 5, 4, 8, 5, 6,
     6, 6, 6, 6, 6, 6, 6, 7, 6, 6, 6, 6, 5, 9, 6, 7,
     5, 5, 5, 5, 5, 5, 5, 6, 5, 5, 5, 5, 4, 8, 5, 6,
     4, 4, 4, 4, 4, 4, 4, 5, 4, 4, 4, 4, 3, 7, 4, 5,
};

static constexpr uint8_t PORT_MASK[3] = {0x00, 0x00, 0xf0};   /* port C: four bits */

M68705P3::M68705P3(const uint8_t eprom[0x800])
{
    memcpy(rom, eprom, sizeof rom);
    memset(ram, 0, sizeof ram);
}

void M68705P3::reset()
{
    sp = 0x7f;
    a = x = 0;
    cc = IF;
    for (int n = 0; n < 3; n++)
        if (ddr[n]) { ddr[n] = 0; port_out(n); }
    /* the timer, as the mask option register (in the EPROM) sets it */
    tdr = 0xff;
    tcr = 0x7f;
    prescale = 0x7f;
    uint8_t mor = rom[0x784];
    if (mor & 0x40) {
        divisor = mor & 7;
        source = (mor & 0x30) >> 4;
    } else {
        divisor = 7;
        source = 0;
    }
    pc = (uint16_t)((rom[0x7fe] << 8 | rom[0x7ff]) & 0x7ff);
}

/* ---- memory and ports ------------------------------------------------- */

uint8_t M68705P3::port_read(int n)
{
    if (n < 2 && port_r) input[n] = port_r(ctx, n) & ~PORT_MASK[n];
    return PORT_MASK[n] | (latch[n] & ddr[n]) | (input[n] & ~ddr[n]);
}

void M68705P3::port_out(int n)
{
    if (!port_w) return;
    /* port A is open drain, with pull-ups */
    uint8_t v = n == 0 ? (uint8_t)(latch[n] | ~ddr[n]) : latch[n];
    port_w(ctx, n, v);
}

uint8_t M68705P3::rd(uint16_t addr)
{
    addr &= 0x7ff;
    if (addr >= 0x80) {
        if (addr >= 0x785 && addr < 0x7f8) return 0xff;   /* the bootstrap ROM, not here */
        return rom[addr];
    }
    if (addr >= 0x10) return ram[addr];
    switch (addr) {
    case 0: case 1: case 2: return port_read(addr);
    case 4: case 5: case 6: case 7: return 0xff;
    case 8: return tdr;
    case 9: return (rom[0x784] & 0x40) ? (tcr | 0x08) : (tcr & ~0x08);
    case 0xb: return 0xff;   /* the EPROM programming register */
    }
    return 0;
}

void M68705P3::wr(uint16_t addr, uint8_t data)
{
    addr &= 0x7ff;
    if (addr >= 0x80) return;
    if (addr >= 0x10) { ram[addr] = data; return; }
    switch (addr) {
    case 0: case 1: case 2: {
        data &= ~PORT_MASK[addr];
        uint8_t diff = latch[addr] ^ data;
        latch[addr] = data;
        if (diff & ddr[addr]) port_out(addr);
        break;
    }
    case 4: case 5: case 6: {
        int n = addr - 4;
        data &= ~PORT_MASK[n];
        if (data != ddr[n]) { ddr[n] = data; port_out(n); }
        break;
    }
    case 8: tdr = data; break;
    case 9: tcr_w(data); break;
    }
}

void M68705P3::push(uint8_t v)
{
    wr(sp, v);
    if (--sp < 0x60) sp = 0x7f;
}

uint8_t M68705P3::pull()
{
    if (++sp > 0x7f) sp = 0x60;
    return rd(sp);
}

/* ---- the timer -------------------------------------------------------- */

void M68705P3::tcr_w(uint8_t data)
{
    bool mor = (rom[0x784] & 0x40) != 0;
    if (mor) data |= 0x10;
    else {
        divisor = data & 7;
        source = (data & 0x30) >> 4;
    }
    if (data & 0x08) prescale = 0;
    tcr = (uint8_t)((tcr & (data & 0x80)) | (data & ~(0x80 | 0x08)));
}

void M68705P3::timer_update(unsigned count)
{
    /* the timer's input pin isn't wired: it reads high, so "clock and
       timer" counts the clock and "timer" counts nothing */
    if (source == 2 || source == 3) return;
    unsigned p = (prescale & ((1u << divisor) - 1)) + count;
    unsigned dec = p >> divisor;
    bool irq = (tdr ? (unsigned)tdr : 256u) <= dec;
    prescale = p & 0x7f;
    tdr = (uint8_t)(tdr - dec);
    if (irq) tcr |= 0x80;
}

/* ---- instructions ----------------------------------------------------- */

void M68705P3::run_to(uint64_t target)
{
    while (cycles < target) step();
}

static inline uint8_t nz(uint8_t &cc, uint8_t r)
{
    cc &= ~(NF | ZF);
    if (r & 0x80) cc |= NF;
    if (!r) cc |= ZF;
    return r;
}

void M68705P3::step()
{
    /* the timer's interrupt is level sensitive: the flag, unless masked */
    if ((tcr & 0x80) && !(tcr & 0x40) && !(cc & IF)) {
        push((uint8_t)pc); push((uint8_t)(pc >> 8));
        push(x); push(a); push(cc);
        cc |= IF;
        pc = (uint16_t)((rom[0x7f8] << 8 | rom[0x7f9]) & 0x7ff);
        cycles += 11;
        timer_update(11);
    }

    uint8_t op = fetch();
    unsigned n = cycle_table[op];
    uint8_t hi = op >> 4;

    if (hi == 0) {            /* BRSET / BRCLR n, direct, relative */
        uint8_t r = rd(fetch());
        int8_t rel = (int8_t)fetch();
        bool bit = (r >> ((op >> 1) & 7)) & 1;
        if (bit) cc |= CF; else cc &= ~CF;
        if (bit == !(op & 1)) pc = (uint16_t)(pc + rel);
    } else if (hi == 1) {     /* BSET / BCLR n, direct */
        uint8_t ea = fetch();
        uint8_t r = rd(ea), b = (uint8_t)(1 << ((op >> 1) & 7));
        wr(ea, (op & 1) ? (r & ~b) : (r | b));
    } else if (hi == 2) {     /* branches */
        int8_t rel = (int8_t)fetch();
        bool f;
        switch ((op >> 1) & 7) {
        case 0: f = true; break;                               /* BRA */
        case 1: f = !(cc & (CF | ZF)); break;                  /* BHI */
        case 2: f = !(cc & CF); break;                         /* BCC */
        case 3: f = !(cc & ZF); break;                         /* BNE */
        case 4: f = !(cc & HF); break;                         /* BHCC */
        case 5: f = !(cc & NF); break;                         /* BPL */
        case 6: f = !(cc & IF); break;                         /* BMC */
        default: f = false; break;                             /* BIL: /INT isn't low */
        }
        if (f == !(op & 1)) pc = (uint16_t)(pc + rel);
    } else if (hi >= 3 && hi <= 7) {   /* read-modify-write */
        uint16_t ea = 0;
        uint8_t v;
        if (hi == 3) ea = fetch();
        else if (hi == 6) ea = (uint16_t)(fetch() + x);
        else if (hi == 7) ea = x;
        if (hi == 4) v = a;
        else if (hi == 5) v = x;
        else if ((op & 0x0f) == 0x0f) v = 0;   /* CLR doesn't read (as MAME) */
        else v = rd(ea);
        bool store = true;
        uint8_t c;
        switch (op & 0x0f) {
        case 0x0:   /* NEG */
            c = v;
            v = (uint8_t)-v;
            nz(cc, v);
            if (c) cc |= CF; else cc &= ~CF;
            break;
        case 0x3:   /* COM */
            v = (uint8_t)~v; nz(cc, v); cc |= CF;
            break;
        case 0x4:   /* LSR */
            if (v & 1) cc |= CF; else cc &= ~CF;
            v >>= 1; nz(cc, v);
            break;
        case 0x6:   /* ROR */
            c = cc & CF;
            if (v & 1) cc |= CF; else cc &= ~CF;
            v = (uint8_t)((v >> 1) | (c << 7)); nz(cc, v);
            break;
        case 0x7:   /* ASR */
            if (v & 1) cc |= CF; else cc &= ~CF;
            v = (uint8_t)((v >> 1) | (v & 0x80)); nz(cc, v);
            break;
        case 0x8:   /* LSL */
            if (v & 0x80) cc |= CF; else cc &= ~CF;
            v <<= 1; nz(cc, v);
            break;
        case 0x9:   /* ROL */
            c = cc & CF;
            if (v & 0x80) cc |= CF; else cc &= ~CF;
            v = (uint8_t)((v << 1) | c); nz(cc, v);
            break;
        case 0xa: v--; nz(cc, v); break;               /* DEC */
        case 0xc: v++; nz(cc, v); break;               /* INC */
        case 0xd: nz(cc, v); store = false; break;     /* TST */
        case 0xf: v = 0; nz(cc, v); break;             /* CLR */
        default: store = false; break;                 /* illegal */
        }
        if (store) {
            if (hi == 4) a = v;
            else if (hi == 5) x = v;
            else wr(ea, v);
        }
    } else if (hi == 8 || hi == 9) {   /* inherent */
        switch (op) {
        case 0x80:   /* RTI */
            cc = pull(); a = pull(); x = pull();
            pc = (uint16_t)(pull() << 8); pc |= pull();
            break;
        case 0x81:   /* RTS */
            pc = (uint16_t)(pull() << 8); pc |= pull();
            break;
        case 0x83:   /* SWI */
            push((uint8_t)pc); push((uint8_t)(pc >> 8));
            push(x); push(a); push(cc);
            cc |= IF;
            pc = (uint16_t)((rom[0x7fc] << 8 | rom[0x7fd]) & 0x7ff);
            break;
        case 0x97: x = a; break;           /* TAX */
        case 0x98: cc &= ~CF; break;       /* CLC */
        case 0x99: cc |= CF; break;        /* SEC */
        case 0x9a: cc &= ~IF; break;       /* CLI */
        case 0x9b: cc |= IF; break;        /* SEI */
        case 0x9c: sp = 0x7f; break;       /* RSP */
        case 0x9f: a = x; break;           /* TXA */
        default: break;                    /* NOP, illegal */
        }
    } else {                           /* hi A-F: register and memory */
        unsigned low = op & 0x0f;
        uint16_t ea = 0;
        bool imm = hi == 0xa;
        if (op == 0xad) {                  /* BSR */
            int8_t rel = (int8_t)fetch();
            push((uint8_t)pc); push((uint8_t)(pc >> 8));
            pc = (uint16_t)(pc + rel);
            goto done;
        }
        if (imm && (low == 0x7 || low == 0xc || low == 0xf)) goto done;   /* illegal */
        switch (hi) {
        case 0xa: ea = pc++; break;
        case 0xb: ea = fetch(); break;
        case 0xc: ea = (uint16_t)(fetch() << 8); ea |= fetch(); break;
        case 0xd: ea = (uint16_t)(fetch() << 8); ea |= fetch(); ea = (uint16_t)(ea + x); break;
        case 0xe: ea = (uint16_t)(fetch() + x); break;
        case 0xf: ea = x; break;
        }
        ea &= 0x7ff;
        uint8_t m, r;
        uint16_t w;
        switch (low) {
        case 0x0:   /* SUB */
        case 0x1:   /* CMP */
        case 0x2:   /* SBC */
        case 0x3:   /* CPX */
            m = rd(ea);
            w = (uint16_t)((low == 3 ? x : a) - m - (low == 2 ? (cc & CF) : 0));
            nz(cc, (uint8_t)w);
            if (w & 0x100) cc |= CF; else cc &= ~CF;
            if (low == 0 || low == 2) a = (uint8_t)w;
            break;
        case 0x4: a &= rd(ea); nz(cc, a); break;          /* AND */
        case 0x5: nz(cc, (uint8_t)(a & rd(ea))); break;   /* BIT */
        case 0x6: a = rd(ea); nz(cc, a); break;           /* LDA */
        case 0x7: wr(ea, a); nz(cc, a); break;            /* STA */
        case 0x8: a ^= rd(ea); nz(cc, a); break;          /* EOR */
        case 0x9:   /* ADC */
        case 0xb:   /* ADD */
            m = rd(ea);
            w = (uint16_t)(a + m + (low == 9 ? (cc & CF) : 0));
            r = (uint8_t)w;
            cc &= ~(HF | CF);
            if ((a ^ m ^ r) & 0x10) cc |= HF;
            if (w & 0x100) cc |= CF;
            a = nz(cc, r);
            break;
        case 0xa: a |= rd(ea); nz(cc, a); break;          /* ORA */
        case 0xc: pc = ea; break;                         /* JMP */
        case 0xd:                                         /* JSR */
            push((uint8_t)pc); push((uint8_t)(pc >> 8));
            pc = ea;
            break;
        case 0xe: x = rd(ea); nz(cc, x); break;           /* LDX */
        case 0xf: wr(ea, x); nz(cc, x); break;            /* STX */
        }
    }
done:
    pc &= 0x7ff;
    cycles += n;
    timer_update(n);
}

void M68705P3::state(StateFile &s)
{
    s.tag("6805");
    s.v(ram); s.v(pc); s.v(sp); s.v(a); s.v(x); s.v(cc);
    s.v(latch); s.v(ddr); s.v(input);
    s.v(tdr); s.v(tcr); s.v(prescale); s.v(divisor); s.v(source);
    s.v(cycles);
    if (s.loading) {
        pc &= 0x7ff;
        if (sp < 0x60 || sp > 0x7f) { sp = 0x7f; s.ok = false; }
        divisor &= 7; source &= 3;
    }
}
