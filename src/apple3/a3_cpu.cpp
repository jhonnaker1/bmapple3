/*
 * BMApple3: the Apple III's 6502 is GSSquared's NMOS 6502 core
 * (third_party/gssquared/src/cpus/base_6502.cpp, GPL-3, Jawaid Bazyar),
 * instantiated here without tracing.
 */
#include "cpus/base_6502.cpp"
#include "a3_cpu.h"

class A3CPU : public CPU6502Core<CPU6502Traits, TraceDisabled> {
public:
    A3CPU(NClock *clock) : CPU6502Core<CPU6502Traits, TraceDisabled>(clock) {}
};

BaseCPU *a3_cpu_create(NClock *clock) { return new A3CPU(clock); }
