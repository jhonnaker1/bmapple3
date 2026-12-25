/*
 * serial.c - the Apple III's serial port, for BMApple3.
 *
 * The core's 6551 (src/apple3/a3acia.cpp) sends and receives bytes at the
 * baud rate the Apple III sets; here they go (serial=):
 *
 *   none           nowhere (the default; what the Apple III sends is lost)
 *   printer        to printer/serial.txt on the card, as a serial printer
 *                  would print it (MAME's -rs232 null_modem -bitb printer.txt)
 *   tcp:HOST:PORT  to a TCP server, both ways (socat's, a terminal
 *                  server's). If it isn't there, or goes, it is tried
 *                  again every few seconds.
 *   listen:PORT    the other way round: waits for a connection to PORT,
 *                  as ADTPro's "localhost" (Serial IP) client makes one
 *                  (MAME's -bitb socket.127.0.0.1:1977; ADTPro's host is
 *                  then the Pi's address), and again when it goes.
 *
 * This file is part of BMApple3, a bare metal Apple III emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "../host.h"
#include "a3core.h"
#include "bmapple3.h"
#include "profiles.h"

enum { SERIAL_NONE, SERIAL_PRINTER, SERIAL_TCP, SERIAL_LISTEN };

static int mode = -1;
static char tcp_host[128], tcp_port[16];
static int listen_port;

static FILE *printer;

/* the TCP connection: connected (>= 0), being made (CONNECTING) or not */
#define CONNECTING (-10)
static volatile int connection = -1;
static double retry_at;
static uint8_t pending[1024];         /* bytes the server hasn't taken yet */
static int pending_len;
static int reported;

const char *bmapple3_serial_setting(void)
{
	return bmapple3_option("serial", "none");
}

static void read_setting(void)
{
	const char *s = bmapple3_serial_setting();
	mode = SERIAL_NONE;
	if (strcmp(s, "printer") == 0) {
		mode = SERIAL_PRINTER;
	} else if (strncmp(s, "listen:", 7) == 0 && atoi(s + 7) > 0) {
		listen_port = atoi(s + 7);
		snprintf(tcp_host, sizeof tcp_host, "listening");
		snprintf(tcp_port, sizeof tcp_port, "%d", listen_port);
		mode = SERIAL_LISTEN;
	} else if (strncmp(s, "tcp:", 4) == 0) {
		const char *colon = strrchr(s + 4, ':');
		if (colon != NULL && colon > s + 4 && colon[1]) {
			size_t n = (size_t) (colon - (s + 4));
			if (n >= sizeof tcp_host)
				n = sizeof tcp_host - 1;
			memcpy(tcp_host, s + 4, n);
			tcp_host[n] = '\0';
			snprintf(tcp_port, sizeof tcp_port, "%s", colon + 1);
			mode = SERIAL_TCP;
		} else {
			printf("BMApple3: serial=%s: should be tcp:HOST:PORT\n", s);
		}
	}
}

static void close_all(void)
{
	if (printer != NULL) {
		fclose(printer);
		printer = NULL;
	}
	if (connection >= 0)
		host_tcp_close(connection);
	connection = -1;
	pending_len = 0;
}

void bmapple3_set_serial(const char *setting)
{
	a3_serial_idle_hook(NULL);
	close_all();
	bmapple3_save_setting("serial", setting);
	read_setting();
	retry_at = 0.0;
	reported = 0;
}

static void connect_job(void *arg)
{
	int c;
	(void) arg;
	c = mode == SERIAL_LISTEN ? host_tcp_accept(listen_port)
	                          : host_tcp_connect(tcp_host, tcp_port);
	__sync_synchronize();
	connection = c >= 0 ? c : -1;
}

static void printer_out(void)
{
	uint8_t buf[256];
	int n;
	while ((n = a3_serial_take(buf, sizeof buf)) > 0) {
		if (printer == NULL) {
			char path[300];
			bmapple3_card_path(path, sizeof path, "printer", "");
			mkdir(path, 0777);
			bmapple3_card_path(path, sizeof path, "printer", "serial.txt");
			printer = fopen(path, "ab");
			if (printer == NULL) {
				printf("BMApple3: cannot write %s\n", path);
				return;
			}
		}
		fwrite(buf, 1, (size_t) n, printer);
	}
}

static void tcp_pump(void)
{
	double now = host_time();
	uint8_t buf[512];
	int n;
	if (connection == CONNECTING)
		return;
	if (connection < 0) {
		if (now < retry_at)
			return;
		retry_at = now + (mode == SERIAL_LISTEN ? 1.0 : 5.0);
		connection = CONNECTING;
		if (!host_run_in_background(connect_job, NULL))
			connection = -1;
		return;
	}
	if (!reported) {
		if (mode == SERIAL_LISTEN)
			printf("BMApple3: serial port: a connection to port %d\n", listen_port);
		else
			printf("BMApple3: serial port connected to %s:%s\n", tcp_host, tcp_port);
		reported = 1;
	}
	/* out: what the Apple III sent, after what the server hasn't taken */
	if (pending_len < (int) sizeof pending)
		pending_len += a3_serial_take(pending + pending_len, (int) sizeof pending - pending_len);
	if (pending_len > 0) {
		n = host_tcp_send(connection, pending, (unsigned) pending_len);
		if (n > 0 && getenv("BMAPPLE3_SERIAL_DEBUG")) {
			int k;
			printf("serial out:");
			for (k = 0; k < n; k++) printf(" %02x", pending[k]);
			printf("\n");
		}
		if (n > 0) {
			memmove(pending, pending + n, (size_t) (pending_len - n));
			pending_len -= n;
		} else if (n < 0) {
			goto broken;
		}
	}
	/* in: as much as the 6551's buffer has room for */
	n = a3_serial_room();
	if (n > (int) sizeof buf)
		n = (int) sizeof buf;
	if (n > 0) {
		n = host_tcp_recv(connection, buf, (unsigned) n);
		if (n > 0 && getenv("BMAPPLE3_SERIAL_DEBUG")) {
			int k;
			printf("serial in:");
			for (k = 0; k < n; k++) printf(" %02x", buf[k]);
			printf("\n");
		}
		if (n > 0)
			a3_serial_give(buf, n);
		else if (n < 0)
			goto broken;
	}
	return;
broken:
	printf("BMApple3: serial port: the connection closed\n");
	host_tcp_close(connection);
	connection = -1;
	pending_len = 0;
	reported = 0;
	retry_at = now + 5.0;
}

/* The Apple III polls the serial port and nothing has come in: a driver
   waiting for an answer (ADTPro's, the VSD's) gives up after a few
   milliseconds of its own time, and a frame's emulation runs in a burst,
   far ahead of the real time the other end answers in. So the bytes are
   moved now, and the emulation is held to real time while it waits, up
   to 2 ms a poll. */
static double anchor_real;
static uint64_t anchor_emu;

static void idle_hook(void)
{
	double real = host_time(), ahead;
	uint64_t emu = a3_time_us();
	ahead = (double) (emu - anchor_emu) / 1e6 - (real - anchor_real);
	if (anchor_real == 0.0 || ahead > 0.1 || ahead < -0.1) {
		anchor_real = real;
		anchor_emu = emu;
		ahead = 0.0;
	}
	if (ahead > 0.0)
		host_sleep_us((unsigned) (ahead > 0.002 ? 2000 : ahead * 1e6 + 1));
	tcp_pump();
}

/* Once a frame. */
void bmapple3_serial_frame(void)
{
	if (mode < 0)
		read_setting();
	switch (mode) {
	case SERIAL_PRINTER:
		printer_out();
		break;
	case SERIAL_TCP:
	case SERIAL_LISTEN:
		tcp_pump();
		a3_serial_idle_hook(connection >= 0 ? idle_hook : NULL);
		break;
	default: {
		uint8_t buf[256];
		while (a3_serial_take(buf, sizeof buf) > 0)
			;
		break;
	}
	}
}

/* Before the Pi reboots: what was printed goes to the card. */
void bmapple3_serial_flush(void)
{
	if (printer != NULL)
		fflush(printer);
}
