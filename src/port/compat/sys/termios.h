/*
 * sys/termios.h - for BMTRS80: what SDLTRS's serial port (trs_uart.c)
 * needs from a host's termios.
 *
 * SDLTRS can pass the TRS-80's RS-232 board through to a serial device of
 * the host's. Circle's newlib has <termios.h> but not the <sys/termios.h>
 * it includes, and the Pi has no serial device for SDLTRS to open, so
 * these are its names with calls that always fail: the TRS-80's RS-232
 * board is there, with nothing connected to it. On the PC (the simulator)
 * the system's own header is used.
 *
 * This file is part of BMTRS80, a bare metal TRS-80 emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifdef BMTRS80_HOST_LIBC
#include_next <sys/termios.h>
#else

#ifndef BMTRS80_SYS_TERMIOS_H_
#define BMTRS80_SYS_TERMIOS_H_

#include <errno.h>

typedef unsigned int tcflag_t;
typedef unsigned char cc_t;
typedef unsigned int speed_t;

#define NCCS 20

struct termios {
	tcflag_t c_iflag, c_oflag, c_cflag, c_lflag;
	cc_t c_cc[NCCS];
	speed_t c_ispeed, c_ospeed;
};

#define B0      0
#define B50     50
#define B75     75
#define B110    110
#define B134    134
#define B150    150
#define B200    200
#define B300    300
#define B600    600
#define B1200   1200
#define B1800   1800
#define B2400   2400
#define B4800   4800
#define B9600   9600
#define B19200  19200
#define B38400  38400
#define B57600  57600
#define B115200 115200

#define CSIZE   0x0300
#define CS5     0x0000
#define CS6     0x0100
#define CS7     0x0200
#define CS8     0x0300
#define CSTOPB  0x0400
#define CREAD   0x0800
#define PARENB  0x1000
#define PARODD  0x2000
#define HUPCL   0x4000
#define CLOCAL  0x8000

#define TCSANOW   0
#define TCSADRAIN 1
#define TCSAFLUSH 2

static inline int tcgetattr(int fd, struct termios *t)
{
	(void) fd;
	(void) t;
	errno = ENOTTY;
	return -1;
}

static inline int tcsetattr(int fd, int when, const struct termios *t)
{
	(void) fd;
	(void) when;
	(void) t;
	errno = ENOTTY;
	return -1;
}

static inline int tcsendbreak(int fd, int duration)
{
	(void) fd;
	(void) duration;
	errno = ENOTTY;
	return -1;
}

static inline int cfsetispeed(struct termios *t, speed_t speed)
{
	t->c_ispeed = speed;
	return 0;
}

static inline int cfsetospeed(struct termios *t, speed_t speed)
{
	t->c_ospeed = speed;
	return 0;
}

#endif /* BMTRS80_SYS_TERMIOS_H_ */
#endif
