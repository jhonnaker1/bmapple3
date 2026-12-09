/*
 * BMApple3: stand-in for GSSquared's cpu.hpp, trimmed to what the 6502 core
 * (third_party/gssquared/src/cpus/base_6502.cpp) uses. The register layout
 * and the comments are GSSquared's:
 *
 *   Copyright (c) 2025-2026 Jawaid Bazyar
 *   GNU General Public License version 3 or later.
 *
 * The MMU here is BMApple3's Apple III bus (src/apple3/apple3.cpp), with
 * two extra hooks the Apple III needs: sync() at each opcode fetch (the
 * 6502 SYNC pin, which ends extended indirect addressing) and a pending NMI.
 */
#pragma once

#include <cstdint>
#include <memory>

#include "gs2.hpp"
#include "cpus/cpu_traits.hpp"

/* newlib's <ctype.h> (the Pi's C library) defines these as its character
   class bits; GSSquared names the 65816 flags with them */
#include <cctype>
#undef _C
#undef _Z
#undef _I
#undef _D
#undef _X
#undef _M
#undef _V
#undef _N
#undef _B
#undef _U
#undef _L
#undef _P
#undef _S

#define BRK_VECTOR    0xFFFE
#define IRQ_VECTOR    0xFFFE
#define RESET_VECTOR  0xFFFC
#define NMI_VECTOR    0xFFFA
#define ABORTB_VECTOR 0xFFF8
#define COP_VECTOR    0xFFF4
#define N_IRQ_VECTOR    0xFFEE
#define N_NMI_VECTOR    0xFFEA
#define N_ABORTB_VECTOR 0xFFE8
#define N_BRK_VECTOR    0xFFE6
#define N_COP_VECTOR    0xFFE4

enum processor_type { PROCESSOR_6502 = 0, PROCESSOR_65C02, PROCESSOR_65816, NUM_PROCESSOR_TYPES };

struct cpu_state;

class MMU {
public:
    uint8_t read(uint32_t address);
    void write(uint32_t address, uint8_t data);
    uint8_t vp_read(uint32_t address) { return read(address); }
    void sync_begin();   /* opcode fetch (or interrupt) starts */
    void sync_end();     /* opcode fetched */
};

typedef void (*wdm_handler_func)(cpu_state *cpu, void *context);
struct wdm_handler_t { wdm_handler_func handler = nullptr; void *context = nullptr; };

struct system_trace_entry_t {
    uint64_t cycle;
    uint32_t operand;
    uint8_t opcode, p, db, pb;
    uint16_t pc, a, x, y, sp, d, data;
    uint32_t eaddr;
    union {
        struct { uint8_t f_irq : 1; uint8_t f_op_sz : 2; uint8_t f_data_sz : 1; uint8_t f_write : 1; };
        uint16_t flags;
    };
    uint16_t unused;
};
struct system_trace_buffer { void add_entry(const system_trace_entry_t &) {} };

struct cpu_state {
    union { struct { uint16_t pc; uint8_t pb; uint8_t unused; }; uint32_t full_pc; };
    union { struct { uint16_t unused_db; uint8_t db; uint8_t unused_db_2; }; uint32_t full_db; };
    union { struct { uint8_t sp_lo; uint8_t sp_hi; }; uint16_t sp; };
    union { struct { uint8_t a_lo; uint8_t a_hi; }; uint16_t a; };
    union { struct { uint8_t x_lo; uint8_t x_hi; }; uint16_t x; };
    union { struct { uint8_t y_lo; uint8_t y_hi; }; uint16_t y; };
    union { struct { uint8_t d_lo; uint8_t d_hi; }; uint16_t d; };
    union {
        struct { uint8_t C : 1; uint8_t Z : 1; uint8_t I : 1; uint8_t D : 1;
                 uint8_t B : 1; uint8_t _unused : 1; uint8_t V : 1; uint8_t N : 1; };
        struct { uint8_t _C : 1; uint8_t _Z : 1; uint8_t _I : 1; uint8_t _D : 1;
                 uint8_t _X : 1; uint8_t _M : 1; uint8_t _V : 1; uint8_t _N : 1; };
        uint8_t p;
    };
    uint8_t E : 1;

    bool clock_stopped = false;
    uint8_t halt = 0;
    bool irq_asserted = 0;
    uint8_t irq_pipe = 0;
    uint64_t reset_asserted = 0;
    bool _reset_pending = false;
    bool nmi_pending = false;   /* BMApple3: edge-triggered NMI */
    bool rdy = false;

    MMU *mmu = nullptr;
    processor_type cpu_type = PROCESSOR_6502;

    bool trace = false;
    system_trace_buffer *trace_buffer = nullptr;
    system_trace_entry_t trace_entry;
    wdm_handler_t wdm_handlers[256] = {};
};

#define HLT_INSTRUCTION 1
#define HLT_USER 2

#define FLAG_C        0x01
#define FLAG_Z        0x02
#define FLAG_I        0x04
#define FLAG_D        0x08
#define FLAG_B        0x10
#define FLAG_UNUSED   0x20
#define FLAG_V        0x40
#define FLAG_N        0x80
