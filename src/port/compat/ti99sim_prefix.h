/*
 * ti99sim_prefix.h - included before every ti99sim source file BMTI994A
 * builds, and the port's C++ files (-include, see ti99sim.mk).
 *
 * Some of ti99sim's files count on headers other files happen to include
 * with GCC's C++ library on Linux (stateobject.cpp uses std::istringstream
 * without <sstream>): they are included here first, so every file builds
 * with the Arm toolchain's library and with the Mac's.
 *
 * This file is part of BMTI994A, a bare metal TI-99/4A emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMTI994A_TI99SIM_PREFIX_H_
#define BMTI994A_TI99SIM_PREFIX_H_

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>

#endif /* BMTI994A_TI99SIM_PREFIX_H_ */
