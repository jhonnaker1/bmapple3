/*
 * endian.h - for ti99sim's include/common.hpp, which includes <endian.h>
 * on everything but Windows: newlib (the Pi's C library) and macOS (the
 * PC simulator's) don't have one. From the compiler's own definitions.
 *
 * This file is part of BMTI994A, a bare metal TI-99/4A emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMTI994A_COMPAT_ENDIAN_H_
#define BMTI994A_COMPAT_ENDIAN_H_

#define __LITTLE_ENDIAN __ORDER_LITTLE_ENDIAN__
#define __BIG_ENDIAN __ORDER_BIG_ENDIAN__
#define __BYTE_ORDER __BYTE_ORDER__

#endif /* BMTI994A_COMPAT_ENDIAN_H_ */
