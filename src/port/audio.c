/*
 * audio.c - the TRS-80's sound output for BMTRS80.
 *
 * SDLTRS makes the TRS-80's sound (the cassette port's bit, and the
 * Orchestra-80/85/90 sound cards) into a ring buffer, through an SDL sound
 * callback (sdl_shim.c); it is taken from there here, converted to the
 * output's rate, the same on both channels unless it is stereo.
 *
 * The emulation keeps to the Pi's clock, never quite the sound output's,
 * so the output is kept about half full: the sound is
 * squeezed or stretched a little, the more the further the buffer is from
 * half full, up to 2% (as BMCoco, BMApple2 and BMAtariST do). Dropping a
 * whole sample, or what doesn't fit, clicks.
 *
 * This file is part of BMTRS80, a bare metal TRS-80 emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>
#include <string.h>

#include "../host.h"
#include "bmtrs80.h"

static unsigned out_rate;            /* 0: no sound */
static unsigned out_latency;         /* frames */
static int16_t silence[2048 * 2];
static int volume = -1;              /* 0-100, -1 until read */

/* ---- Volume ---------------------------------------------------------------- */

int bmtrs80_volume(void)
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

void bmtrs80_set_volume(int v)
{
	char text[8];
	volume = v < 0 ? 0 : v > 100 ? 100 : v;
	snprintf(text, sizeof text, "%d", volume);
	if (!host_option_set("volume", text) || !host_options_save())
		printf("BMTRS80: cannot save volume= in bmtrs80.cfg\n");
}

/* N stereo frames to the output, at the volume. */
static void write_frames(const int16_t *samples, unsigned n)
{
	static int16_t scaled[1024 * 2];
	int v = bmtrs80_volume();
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

unsigned bmtrs80_sound_open(void)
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
		printf("BMTRS80: sound buffer %u ms is too short on this Pi; using %u ms\n",
		       ms, host_sound_min_buffer_ms());
		ms = host_sound_min_buffer_ms();
	}
	/* The output may run at another rate (the VideoCore's 44.1 kHz on the
	   Pi Zero to 3).  The
	   latency is asked for in 44.1 kHz frames (host.h). */
	out_rate = host_sound_open(AO_RATE, 2, 44100 * ms / 1000);
	out_latency = (out_rate ? out_rate : AO_RATE) * ms / 1000;
	if (out_rate == 0)
		printf("BMTRS80: no sound\n");
	return out_rate;
}

unsigned bmtrs80_sound_rate(void)
{
	return out_rate;
}

void bmtrs80_feed_silence(void)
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

/* SDLTRS's sound since the last call (at its own rate, mono or the
   Orchestra-90's stereo), converted to the output's rate and played; or
   silence while it plays none. Called whenever SDLTRS looks for events
   (sdl_shim.c), a few dozen times a second. SDLTRS's callback gives
   silence for what it hasn't made yet, so as much is taken as the time
   since the last call is worth. */
void bmtrs80_sound_frame(void)
{
	static double last, carry;
	static int16_t in[PLAY_CHUNK * 2], stereo[PLAY_CHUNK * 2], out[(PLAY_CHUNK * 2 + 1) * 2];
	int rate, channels;
	double now = host_time(), exact;
	unsigned n;
	if (out_rate == 0 || !bmtrs80_sdl_audio(&rate, &channels) || rate <= 0) {
		last = now;
		carry = 0.0;
		bmtrs80_feed_silence();
		return;
	}
	if (last == 0.0 || now - last > 0.25) {
		last = now;
		carry = 0.0;
		return;
	}
	exact = (now - last) * rate + carry;
	last = now;
	n = (unsigned) exact;
	carry = exact - n;
	while (n > 0) {
		unsigned chunk = n > PLAY_CHUNK / 2 ? PLAY_CHUNK / 2 : n, i, want;
		bmtrs80_sdl_audio_pull(in, (int) chunk);
		for (i = 0; i < chunk; i++) {
			if (channels == 2) {
				stereo[i * 2] = in[i * 2];
				stereo[i * 2 + 1] = in[i * 2 + 1];
			} else {
				stereo[i * 2] = stereo[i * 2 + 1] = in[i];
			}
		}
		want = (unsigned) ((uint64_t) chunk * out_rate / (unsigned) rate);
		if (want > PLAY_CHUNK)
			want = PLAY_CHUNK;
		if (want != chunk && want > 0) {
			resample(stereo, chunk, out, want);
			play_chunk(out, want);
		} else {
			play_chunk(stereo, chunk);
		}
		n -= chunk;
	}
}
