/*
 * screen_capture.h - PNG captures of the Apple III's screen (screen_capture.c).
 *
 * The request functions for the web UI are from BMA800XL's
 * screen_capture_request.h, through BMNeXT and BMAmiga.
 *
 * This file is part of BMApple3, a bare metal Apple III emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMAPPLE3_SCREEN_CAPTURE_H_
#define BMAPPLE3_SCREEN_CAPTURE_H_

#include <stddef.h>

/* "000001-apple3-256k.png", with the memory's size. */
#define BMAPPLE3_CAPTURE_NUMBER_WIDTH 6
#define BMAPPLE3_CAPTURE_NUMBER_MAX 999999U
#define BMAPPLE3_CAPTURE_LABEL_MAX 40
#define BMAPPLE3_CAPTURE_FILENAME_MAX \
	(BMAPPLE3_CAPTURE_NUMBER_WIDTH + 1 + BMAPPLE3_CAPTURE_LABEL_MAX + 4)

#ifdef __cplusplus
extern "C" {
#endif

/* The key (Shift+F12): a capture of the next picture. */
void bmapple3_capture_key(void);

/* Called while the Apple III runs (platform.c): saves its picture, if a capture
   was asked for (TRUE: it took a while). */
int bmapple3_do_captures(void);
/* While a menu waits: the web UI is told that there is no picture. */
void bmapple3_refuse_captures(void);

/* For the web UI. Only the caller whose request was accepted (not 0) may
   collect its result; with TIMEOUT it gives up. */
enum bmapple3_capture_result {
	BMAPPLE3_CAPTURE_PENDING, BMAPPLE3_CAPTURE_SAVED,
	BMAPPLE3_CAPTURE_FAILED, BMAPPLE3_CAPTURE_TIMED_OUT
};
int bmapple3_request_screen_capture(void);
enum bmapple3_capture_result
bmapple3_screen_capture_result(char name[BMAPPLE3_CAPTURE_FILENAME_MAX], int timeout);

#ifdef __cplusplus
}
#endif

#endif /* BMAPPLE3_SCREEN_CAPTURE_H_ */
