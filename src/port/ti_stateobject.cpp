/*
 * ti_stateobject.cpp - ti99sim's saved state sections (src/core/
 * stateobject.cpp), with the sizes of number it saves on every computer.
 *
 * stateobject.cpp makes its store() and load() for uint8_t to uint64_t
 * and int; the disk controller saves size_t's too, which on Linux on a PC
 * (ti99sim's home) is uint64_t, but not on the Pi's 32-bit kernels
 * (unsigned int, where uint32_t is unsigned long) or on a Mac (unsigned
 * long, where uint64_t is unsigned long long). stateobject.cpp is built
 * here, as it is, with those made as well.
 *
 * This file is part of BMTI994A, a bare metal TI-99/4A emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include "../../third_party/ti99sim/src/core/stateobject.cpp"

/* Taking their addresses makes the compiler make them (an explicit
   instantiation could repeat one of stateobject.cpp's). */
template <typename T>
using store_t = void (sStateSection::*)(const std::string &, const T &, SaveFormat);
template <typename T>
using load_t = void (sStateSection::*)(const std::string &, T &, SaveFormat) const;

__attribute__((used)) store_t<unsigned int> bmti994a_store_uint = &sStateSection::store;
__attribute__((used)) store_t<unsigned long> bmti994a_store_ulong = &sStateSection::store;
__attribute__((used)) store_t<unsigned long long> bmti994a_store_ullong = &sStateSection::store;
__attribute__((used)) load_t<unsigned int> bmti994a_load_uint = &sStateSection::load;
__attribute__((used)) load_t<unsigned long> bmti994a_load_ulong = &sStateSection::load;
__attribute__((used)) load_t<unsigned long long> bmti994a_load_ullong = &sStateSection::load;
