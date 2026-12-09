/*
 * audio.c - the Apple III's sound output for BMApple3.
 *
 * The core (src/apple3) makes the Apple III's sound, its bell and its
 * 6-bit DAC, as mono samples at the output's rate; they are taken from it
 * once an emulated frame and played on both channels.
 *
 * The emulation keeps to the Pi's clock, never quite the sound output's,
 * so the output is kept about half full: the sound is
 * squeezed or stretched a little, the more the further the buffer is from
 * half full, up to 2% (as BMCoco, BMApple2 and BMAtariST do). Dropping a
 * whole sample, or what doesn't fit, clicks.
 *
 * This file is part of BMApple3, a bare metal Apple III emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>
#include <string.h>

#include "../host.h"
#include "bmapple3.h"
#include "a3core.h"

static unsigned out_rate;            /* 0: no sound */
static unsigned out_latency;         /* frames */
static int16_t silence[2048 * 2];
static int volume = -1;              /* 0-100, -1 until read */

/* ---- Volume ---------------------------------------------------------------- */

int bmapple3_volume(void)
{
	if (volume < 0) {
		volume = host_option_int("volume", 100);
		if (volume < 0)
			volume = 0;
		if (volume > 100)
			volume = 100;
	}
	return volume;
}

void bmapple3_set_volume(int v)
{
	char text[8];
	volume = v < 0 ? 0 : v > 100 ? 100 : v;
	snprintf(text, sizeof text, "%d", volume);
	if (!host_option_set("volume", text) || !host_options_save())
		printf("BMApple3: cannot save volume= in bmapple3.cfg\n");
}

/* N stereo frames to the output, at the volume. */
static void write_frames(const int16_t *samples, unsigned n)
{
	static int16_t scaled[1024 * 2];
	int v = bmapple3_volume();
	if (v >= 100) {
		host_sound_write(samples, n);
		return;
	}
	while (n > 0) {
		unsigned chunk = n > 1024 ? 1024 : n, i;
		for (i = 0; i < chunk * 2; i++)
			scaled[i] = (int16_t) (samples[i] * v / 100);
		host_sound_write(scaled, chunk);
		samples += chunk * 2;
		n -= chunk;
	}
}

/* ---- Output ---------------------------------------------------------------- */

#define AO_RATE 48000

unsigned bmapple3_sound_open(void)
{
	unsigned ms = (unsigned) host_option_int("audio_buffer_ms", 60);
	if (ms < 20)
		ms = 20;
	if (ms > 500)
		ms = 500;
	/* The Pi 5's HDMI sound takes 32 ms blocks and pads a short one with
	   silence, so a buffer shorter than a frame's whole blocks breaks up
	   (from BMA800XL: 40 ms on the Pi 5, 32 ms on the Pi 4). */
	if (ms < host_sound_min_buffer_ms()) {
		printf("BMApple3: sound buffer %u ms is too short on this Pi; using %u ms\n",
		       ms, host_sound_min_buffer_ms());
		ms = host_sound_min_buffer_ms();
	}
	/* The output may run at another rate (the VideoCore's 44.1 kHz on the
	   Pi Zero to 3).  The
	   latency is asked for in 44.1 kHz frames (host.h). */
	out_rate = host_sound_open(AO_RATE, 2, 44100 * ms / 1000);
	out_latency = (out_rate ? out_rate : AO_RATE) * ms / 1000;
	if (out_rate == 0)
		printf("BMApple3: no sound\n");
	return out_rate;
}

unsigned bmapple3_sound_rate(void)
{
	return out_rate;
}

void bmapple3_feed_silence(void)
{
	unsigned frames;
	if (out_rate == 0)
		return;
	frames = host_sound_free_frames();
	if (frames > out_latency / 2) {
		frames -= out_latency / 2;
		while (frames > 0) {
			unsigned n = frames > 2048 ? 2048 : frames;
			host_sound_write(silence, n);
			frames -= n;
		}
	}
}

#define PLAY_CHUNK 512

/* N stereo frames resampled to WANT (linear interpolation, in 16.16 fixed
   point) into OUT. */
static void resample(const int16_t *in, unsigned n, int16_t *out, unsigned want)
{
	unsigned i, ch;
	for (i = 0; i < want; i++) {
		uint32_t pos = want > 1 ? (uint32_t) (((uint64_t) i * (n - 1) << 16) / (want - 1)) : 0;
		unsigned k = pos >> 16;
		int frac = (int) (pos & 0xffff);
		for (ch = 0; ch < 2; ch++) {
			int a = in[k * 2 + ch];
			int b = k + 1 < n ? in[(k + 1) * 2 + ch] : a;
			out[i * 2 + ch] = (int16_t) (a + (((b - a) * frac) >> 16));
		}
	}
}

/* Up to PLAY_CHUNK stereo frames to the output, squeezed or stretched to
   keep the buffer about half full. */
static void play_chunk(const int16_t *samples, unsigned n)
{
	static int16_t buf[(PLAY_CHUNK * 2 + 1) * 2];
	static double carry;   /* the fraction of a frame left over */
	unsigned free_frames, used, want;
	free_frames = host_sound_free_frames();
	used = free_frames < out_latency ? out_latency - free_frames : 0;
	if (n < 2) {
		want = n;
	} else if (used < out_latency / 4) {
		/* Running dry (the emulation slower than real time: a Pi too
		   slow for it): stretched to up to twice its length, lower in
		   pitch, rather than gaps. */
		unsigned quarter = out_latency / 4;
		want = n + 1 + n * (quarter - used) / quarter;
		if (want > PLAY_CHUNK * 2 + 1)
			want = PLAY_CHUNK * 2 + 1;
		carry = 0.0;
	} else {
		double half = out_latency / 2.0;
		double error = (half - used) / half;   /* 1 empty, -1 full */
		double exact;
		if (error > 1.0)
			error = 1.0;
		if (error < -1.0)
			error = -1.0;
		exact = n * (1.0 + 0.02 * error) + carry;
		want = (unsigned) exact;
		carry = exact - want;
	}
	if (want != n) {
		resample(samples, n, buf, want);
		samples = buf;
		n = want;
	}
	if (n > free_frames)
		n = free_frames;          /* no room at all (far ahead): drop it */
	if (n > 0)
		write_frames(samples, n);
}

/* The Apple III's sound since the last call (the core makes it at the
   output's rate, mono), played. Called once an emulated frame. */
void bmapple3_sound_frame(void)
{
	static int16_t in[PLAY_CHUNK], stereo[PLAY_CHUNK * 2];
	int n, i;
	if (out_rate == 0) {
		int16_t drop[256];
		while (a3_audio_read(drop, 256) > 0)
			;
		return;
	}
	a3_audio_rate((int) out_rate);
	while ((n = a3_audio_read(in, PLAY_CHUNK / 2)) > 0) {
		for (i = 0; i < n; i++)
			stereo[i * 2] = stereo[i * 2 + 1] = in[i];
		play_chunk(stereo, (unsigned) n);
	}
}
