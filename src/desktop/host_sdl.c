/*
 * host_sdl.c - BMApple3 on a desktop: src/host.h on SDL3.
 *
 * The Apple III core (src/apple3) and the port (src/port: the main loop,
 * the F12 menu, the on-screen display) are the Pi's own; this file gives
 * them a window, sound, the keyboard, gamepads and the mouse through SDL3,
 * in place of the Circle kernel (src/kernel.cpp).
 *
 * The emulator runs on the main thread, as SDL wants on macOS, and owns the
 * loop as it does on the Pi: SDL's events are taken whenever the emulator
 * calls in (each frame, and while it waits).
 *
 * The "SD card" is a folder: Documents/BMApple3 by default, or root=FOLDER
 * on the command line, holding roms/, disks/, harddisks/, states/ and
 * bmapple3.cfg as the Pi's card does. Settings can be given on the command
 * line as in cmdline.txt (name=value); the menu's changes go to
 * bmapple3.cfg and win over them. A disk image or saved state dropped on
 * the window goes in .D1 and the Apple III starts from it.
 *
 * This file is part of BMApple3, a bare metal Apple III emulator for
 * the Raspberry Pi. See LICENSE for licensing details.
 */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <direct.h>
typedef SOCKET sock_t;
#define sock_close closesocket
#else
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
typedef int sock_t;
#define sock_close close
#endif

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <miniz.h>

#include "../host.h"
#include "icon/icon64.h"

/* From src/port/platform.c */
extern void bmapple3_main(void);
void bmapple3_request_power(int power_off);
void emu_autostart_interrupt(const char *path);

#define APP_NAME "BMApple3"

static char **saved_argv;

/* Windows' paths with / (the port's file browser and card paths use it;
   Windows takes either) */
static void forward_slashes(char *path)
{
#ifdef _WIN32
	for (; *path; path++)
		if (*path == '\\')
			*path = '/';
#else
	(void) path;
#endif
}

static void pump(void);

/* ---- Options ---------------------------------------------------------------- */

/* name=value from the command line, then the menu's (bmapple3.cfg). */
#define MAX_OPTS 64
static char arg_name[MAX_OPTS][32], arg_value[MAX_OPTS][256];
static int n_args;
static char set_name[MAX_OPTS][32], set_value[MAX_OPTS][256];
static int n_set;
static char root_dir[1024];
static char cfg_path[1100];

static int find(char names[][32], int n, const char *name)
{
	int i;
	for (i = 0; i < n; i++)
		if (strcmp(names[i], name) == 0)
			return i;
	return -1;
}

int host_option_set(const char *name, const char *value)
{
	int i = find(set_name, n_set, name);
	if (i < 0) {
		if (n_set == MAX_OPTS)
			return 0;
		i = n_set++;
		SDL_strlcpy(set_name[i], name, sizeof set_name[i]);
	}
	SDL_strlcpy(set_value[i], value, sizeof set_value[i]);
	return 1;
}

int host_options_save(void)
{
	FILE *f = fopen(cfg_path, "w");
	int i;
	if (f == NULL)
		return 0;
	for (i = 0; i < n_set; i++)
		fprintf(f, "%s=%s\n", set_name[i], set_value[i]);
	return fclose(f) == 0;
}

static void load_settings(void)
{
	char line[400];
	FILE *f = fopen(cfg_path, "r");
	if (f == NULL)
		return;
	while (fgets(line, sizeof line, f)) {
		char *eq = strchr(line, '=');
		if (line[0] == '#' || eq == NULL)
			continue;
		*eq = '\0';
		eq[1 + strcspn(eq + 1, "\r\n")] = '\0';
		host_option_set(line, eq + 1);
	}
	fclose(f);
}

const char *host_option(const char *name, const char *default_value)
{
	static char ret[8][256];
	static int slot;
	const char *v = NULL;
	int i;
	if (strcmp(name, "root") == 0)
		return root_dir;
	if ((i = find(arg_name, n_args, name)) >= 0)
		v = arg_value[i];
	if ((i = find(set_name, n_set, name)) >= 0)
		v = set_value[i];
	if (v == NULL)
		return default_value;
	slot = (slot + 1) % 8;
	SDL_strlcpy(ret[slot], v, sizeof ret[slot]);
	return ret[slot];
}

int host_option_int(const char *name, int default_value)
{
	const char *v = host_option(name, NULL);
	return v ? atoi(v) : default_value;
}

double host_option_double(const char *name, double default_value)
{
	const char *v = host_option(name, NULL);
	return v ? atof(v) : default_value;
}

/* ---- Time ----------------------------------------------------------------- */

double host_time(void)
{
	return (double) SDL_GetTicksNS() / 1e9;
}

void host_sleep_us(unsigned us)
{
	pump();
	SDL_DelayPrecise((Uint64) us * 1000);
}

void host_yield(void)
{
	pump();
}

/* ---- Video ---------------------------------------------------------------- */

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;
static uint16_t *fb;
static int fb_w, fb_h;
static SDL_FRect view = {0, 0, 640, 460};
static double view_aspect = 4.0 / 3.0;
static int fullscreen;
static int vsync;

int host_video_init(int width, int height, uint16_t **pixels, int *pitch)
{
	char title[64];
	snprintf(title, sizeof title, "%s", APP_NAME);
	window = SDL_CreateWindow(title, 1120, 840, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
	if (window == NULL) {
		fprintf(stderr, "%s: no window: %s\n", APP_NAME, SDL_GetError());
		return -1;
	}
	SDL_SetWindowMinimumSize(window, 320, 240);
#ifndef __APPLE__
	/* the Mac's comes from the app bundle */
	{
		SDL_Surface *icon = SDL_CreateSurfaceFrom(64, 64, SDL_PIXELFORMAT_ABGR8888,
		                                          (void *) icon64, 64 * 4);
		if (icon != NULL) {
			SDL_SetWindowIcon(window, icon);
			SDL_DestroySurface(icon);
		}
	}
#endif
	renderer = SDL_CreateRenderer(window, NULL);
	if (renderer == NULL) {
		fprintf(stderr, "%s: no renderer: %s\n", APP_NAME, SDL_GetError());
		return -1;
	}
	/* Each picture shown at the display's refresh: without it a window
	   can tear (Wine shows it; full screen would). The emulator still keeps
	   to its own clock (59.94 Hz); vsync=0 turns it off. */
	vsync = host_option_int("vsync", 1) != 0;
	SDL_SetRenderVSync(renderer, vsync ? 1 : 0);
	texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
	                            width, height);
	if (texture == NULL) {
		fprintf(stderr, "%s: no texture: %s\n", APP_NAME, SDL_GetError());
		return -1;
	}
	SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
	fb_w = width;
	fb_h = height;
	fb = SDL_calloc((size_t) width * height, 2);
	if (fb == NULL)
		return -1;
	*pixels = fb;
	*pitch = width * 2;
	return 0;
}

void host_video_set_view(int x, int y, int w, int h, double aspect)
{
	view.x = (float) x;
	view.y = (float) y;
	view.w = (float) w;
	view.h = (float) h;
	view_aspect = aspect > 0.1 ? aspect : (double) w / h;
}

static void draw(void)
{
	int ww, wh;
	SDL_FRect dst;
	SDL_UpdateTexture(texture, NULL, fb, fb_w * 2);
	SDL_GetRenderOutputSize(renderer, &ww, &wh);
	/* the largest picture of the view's aspect that fits */
	if ((double) ww / wh > view_aspect) {
		dst.h = (float) wh;
		dst.w = (float) (wh * view_aspect);
	} else {
		dst.w = (float) ww;
		dst.h = (float) (ww / view_aspect);
	}
	dst.x = (ww - dst.w) / 2;
	dst.y = (wh - dst.h) / 2;
	SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
	SDL_RenderClear(renderer);
	SDL_RenderTexture(renderer, texture, &view, &dst);
	SDL_RenderPresent(renderer);
}

void host_video_present(int wait_vsync)
{
	pump();
	draw();
	if (wait_vsync && !vsync) {
		/* a 60 Hz display's next refresh (only used to measure it) */
		double period = 1.0 / 60.0, t = host_time();
		double next = ((long) (t / period) + 1) * period;
		SDL_DelayPrecise((Uint64) ((next - t) * 1e9));
	}
}

/* ---- Sound ---------------------------------------------------------------- */

static SDL_AudioStream *stream;
static int snd_channels = 1;
static unsigned snd_capacity;   /* frames */

unsigned host_sound_open(unsigned freq, int channels, unsigned latency_frames)
{
	SDL_AudioSpec spec;
	spec.format = SDL_AUDIO_S16;
	spec.channels = channels;
	spec.freq = (int) freq;
	stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
	if (stream == NULL) {
		fprintf(stderr, "%s: no sound: %s\n", APP_NAME, SDL_GetError());
		return 0;
	}
	snd_channels = channels;
	snd_capacity = (unsigned) ((unsigned long) latency_frames * freq / 44100);
	SDL_ResumeAudioStreamDevice(stream);
	return freq;
}

void host_sound_close(void)
{
	if (stream != NULL)
		SDL_DestroyAudioStream(stream);
	stream = NULL;
}

unsigned host_sound_free_frames(void)
{
	int queued;
	unsigned frames;
	if (stream == NULL)
		return 0;
	queued = SDL_GetAudioStreamQueued(stream);
	frames = queued < 0 ? 0 : (unsigned) queued / (2u * snd_channels);
	return frames >= snd_capacity ? 0 : snd_capacity - frames;
}

unsigned host_sound_min_buffer_ms(void)
{
	return 0;
}

void host_sound_write(const int16_t *samples, unsigned frames)
{
	if (stream != NULL)
		SDL_PutAudioStreamData(stream, samples, (int) (frames * 2 * snd_channels));
}

/* ---- Input ---------------------------------------------------------------- */

#define QSIZE 1024
static int q_usage[QSIZE], q_pressed[QSIZE];
static int q_head, q_tail;
static unsigned char key_state[256];
static int mouse_dx, mouse_dy, mouse_buttons, mouse_seen;

static void push_key(int usage, int pressed)
{
	int next = (q_head + 1) % QSIZE;
	if (next == q_tail)
		return;
	q_usage[q_head] = usage;
	q_pressed[q_head] = pressed;
	q_head = next;
}

int host_key_event(int *usage, int *pressed)
{
	pump();
	if (q_tail == q_head)
		return 0;
	*usage = q_usage[q_tail];
	*pressed = q_pressed[q_tail];
	key_state[*usage & 0xff] = (unsigned char) *pressed;
	q_tail = (q_tail + 1) % QSIZE;
	return 1;
}

int host_key_down(int usage)
{
	return key_state[usage & 0xff];
}

unsigned host_key_modifiers(void)
{
	unsigned m = 0;
	int i;
	for (i = 0; i < 8; i++)
		if (key_state[0xe0 + i])
			m |= 1u << i;
	return m;
}

/* Keys held when the window loses the keyboard are let go. */
static void release_all_keys(void)
{
	int u;
	for (u = 0; u < 256; u++)
		if (key_state[u])
			push_key(u, 0);
}

static SDL_Gamepad *pads[HOST_PADS];

static void pad_added(SDL_JoystickID id)
{
	int i;
	for (i = 0; i < HOST_PADS; i++)
		if (pads[i] != NULL && SDL_GetGamepadID(pads[i]) == id)
			return;
	for (i = 0; i < HOST_PADS; i++)
		if (pads[i] == NULL) {
			pads[i] = SDL_OpenGamepad(id);
			return;
		}
}

static void pad_removed(SDL_JoystickID id)
{
	int i;
	for (i = 0; i < HOST_PADS; i++)
		if (pads[i] != NULL && SDL_GetGamepadID(pads[i]) == id) {
			SDL_CloseGamepad(pads[i]);
			pads[i] = NULL;
		}
}

int host_pad_state(int pad)
{
	static const struct { SDL_GamepadButton b; int bit; } map[] = {
		{SDL_GAMEPAD_BUTTON_SOUTH, HOST_PAD_A},
		{SDL_GAMEPAD_BUTTON_EAST, HOST_PAD_B},
		{SDL_GAMEPAD_BUTTON_WEST, HOST_PAD_X},
		{SDL_GAMEPAD_BUTTON_NORTH, HOST_PAD_Y},
		{SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, HOST_PAD_L},
		{SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, HOST_PAD_R},
		{SDL_GAMEPAD_BUTTON_BACK, HOST_PAD_SELECT},
		{SDL_GAMEPAD_BUTTON_START, HOST_PAD_START},
		{SDL_GAMEPAD_BUTTON_GUIDE, HOST_PAD_HOME},
		{SDL_GAMEPAD_BUTTON_DPAD_UP, HOST_PAD_UP},
		{SDL_GAMEPAD_BUTTON_DPAD_DOWN, HOST_PAD_DOWN},
		{SDL_GAMEPAD_BUTTON_DPAD_LEFT, HOST_PAD_LEFT},
		{SDL_GAMEPAD_BUTTON_DPAD_RIGHT, HOST_PAD_RIGHT},
	};
	unsigned i;
	int bits = 0;
	if (pad < 0 || pad >= HOST_PADS || pads[pad] == NULL)
		return -1;
	for (i = 0; i < sizeof map / sizeof map[0]; i++)
		if (SDL_GetGamepadButton(pads[pad], map[i].b))
			bits |= map[i].bit;
	return bits;
}

int host_pad_axis(int pad, int axis)
{
	if (pad < 0 || pad >= HOST_PADS || pads[pad] == NULL || axis < 0 || axis > 1)
		return -1;
	return SDL_GetGamepadAxis(pads[pad], axis ? SDL_GAMEPAD_AXIS_LEFTY : SDL_GAMEPAD_AXIS_LEFTX)
	       + 32768;
}

int host_mouse_read(int *dx, int *dy, int *buttons)
{
	if (!mouse_seen)
		return 0;
	*dx = mouse_dx;
	*dy = mouse_dy;
	*buttons = mouse_buttons;
	mouse_dx = mouse_dy = 0;
	return 1;
}

int host_gpio_joystick(int port)
{
	(void) port;
	return 0;
}

/* No USB sticks: the desktop's own folders are in the file browser. */
unsigned host_usb_stick(int n)
{
	(void) n;
	return 0;
}

const char *host_usb_root(int n)
{
	static const char *const root[HOST_USB_STICKS] = {"USB:/", "USB2:/", "USB3:/"};
	return n >= 0 && n < HOST_USB_STICKS ? root[n] : NULL;
}

/* ---- Events ----------------------------------------------------------------- */

static void toggle_fullscreen(void)
{
	fullscreen = !fullscreen;
	SDL_SetWindowFullscreen(window, fullscreen);
}

static void pump(void)
{
	SDL_Event e;
	while (SDL_PollEvent(&e)) {
		switch (e.type) {
		case SDL_EVENT_QUIT:
			/* the disks are written back, then host_power_off() */
			bmapple3_request_power(1);
			break;
		case SDL_EVENT_KEY_DOWN:
		case SDL_EVENT_KEY_UP:
			if (e.key.repeat)
				break;
			/* Alt+Enter (Cmd+Enter on a Mac) or F11: full screen */
			if (e.type == SDL_EVENT_KEY_DOWN
			    && ((e.key.scancode == SDL_SCANCODE_RETURN && (e.key.mod & (SDL_KMOD_ALT | SDL_KMOD_GUI)))
			        || e.key.scancode == SDL_SCANCODE_F11)) {
				toggle_fullscreen();
				break;
			}
			/* SDL's scancodes are the USB HID usages the core takes */
			if (e.key.scancode > 0 && e.key.scancode < 256)
				push_key((int) e.key.scancode, e.type == SDL_EVENT_KEY_DOWN);
			break;
		case SDL_EVENT_WINDOW_FOCUS_LOST:
			release_all_keys();
			break;
		case SDL_EVENT_MOUSE_MOTION:
			mouse_dx += (int) e.motion.xrel;
			mouse_dy += (int) e.motion.yrel;
			mouse_seen = 1;
			break;
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_MOUSE_BUTTON_UP: {
			int bit = e.button.button == SDL_BUTTON_LEFT ? 1
			        : e.button.button == SDL_BUTTON_RIGHT ? 2
			        : e.button.button == SDL_BUTTON_MIDDLE ? 4 : 0;
			if (e.button.down)
				mouse_buttons |= bit;
			else
				mouse_buttons &= ~bit;
			mouse_seen = 1;
			break;
		}
		case SDL_EVENT_GAMEPAD_ADDED:
			pad_added(e.gdevice.which);
			break;
		case SDL_EVENT_GAMEPAD_REMOVED:
			pad_removed(e.gdevice.which);
			break;
		case SDL_EVENT_DROP_FILE:
			if (e.drop.data != NULL) {
				char path[1024];
				SDL_strlcpy(path, e.drop.data, sizeof path);
				forward_slashes(path);
				emu_autostart_interrupt(path);
			}
			break;
		default:
			break;
		}
	}
}

/* ---- Files ------------------------------------------------------------------ */

struct dialog {
	volatile int done;
	char path[1024];
};

static void SDLCALL dialog_done(void *userdata, const char *const *files, int filter)
{
	struct dialog *d = userdata;
	(void) filter;
	d->path[0] = '\0';
	if (files != NULL && files[0] != NULL)
		SDL_strlcpy(d->path, files[0], sizeof d->path);
	d->done = 1;
}

int host_choose_file(const char *title, char *dir, size_t dir_size,
                     const char *const exts[], char *path, size_t path_size)
{
	static char pattern[256];
	SDL_DialogFileFilter filter[2];
	SDL_PropertiesID props = SDL_CreateProperties();
	struct dialog d;
	char start[1024];
	int i;
	pattern[0] = '\0';
	for (i = 0; exts != NULL && exts[i] != NULL; i++) {
		if (i)
			SDL_strlcat(pattern, ";", sizeof pattern);
		SDL_strlcat(pattern, exts[i], sizeof pattern);
	}
	filter[0].name = title;
	filter[0].pattern = pattern[0] ? pattern : "*";
	filter[1].name = "All files";
	filter[1].pattern = "*";
	SDL_strlcpy(start, dir, sizeof start);
#ifdef _WIN32
	for (i = 0; start[i]; i++)
		if (start[i] == '/')
			start[i] = '\\';
#endif
	SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_FILTERS_POINTER, filter);
	/* "All files" only where filters are a choice (macOS shows the
	   files of all of them at once) */
#ifdef __APPLE__
	SDL_SetNumberProperty(props, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, 1);
#else
	SDL_SetNumberProperty(props, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, 2);
#endif
	SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_WINDOW_POINTER, window);
	SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_LOCATION_STRING, start);
	SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_TITLE_STRING, title);
	d.done = 0;
	d.path[0] = '\0';
	release_all_keys();
	SDL_ShowFileDialogWithProperties(SDL_FILEDIALOG_OPENFILE, dialog_done, &d, props);
	/* the dialog's answer comes with the events (or from another thread) */
	while (!d.done) {
		SDL_PumpEvents();
		SDL_Delay(10);
	}
	SDL_DestroyProperties(props);
	if (d.path[0] == '\0')
		return 0;
	forward_slashes(d.path);
	SDL_strlcpy(path, d.path, path_size);
	SDL_strlcpy(dir, d.path, dir_size);
	{
		char *slash = strrchr(dir, '/');
		if (slash != NULL)
			slash[1] = '\0';
	}
	return 1;
}

/* MAME's zips in the card's roms folder (apple3.zip, a2cffa02.zip...):
   the files in them that aren't there yet are taken out, under their own
   names, as the Pi wants them. */
static void unpack_zip(const char *zip_path, const char *roms)
{
	mz_zip_archive zip;
	mz_uint i;
	memset(&zip, 0, sizeof zip);
	if (!mz_zip_reader_init_file(&zip, zip_path, 0))
		return;
	for (i = 0; i < mz_zip_reader_get_num_files(&zip); i++) {
		mz_zip_archive_file_stat st;
		const char *name;
		char out[1200];
		if (!mz_zip_reader_file_stat(&zip, i, &st) || st.m_is_directory)
			continue;
		name = strrchr(st.m_filename, '/');
		name = name ? name + 1 : st.m_filename;
		if (name[0] == '\0' || name[0] == '.')
			continue;
		snprintf(out, sizeof out, "%s/%s", roms, name);
		if (SDL_GetPathInfo(out, NULL))
			continue;
		if (mz_zip_reader_extract_to_file(&zip, i, out, 0))
			fprintf(stderr, "%s: %s from %s\n", APP_NAME, name, zip_path);
	}
	mz_zip_reader_end(&zip);
}

static SDL_EnumerationResult SDLCALL found_zip(void *roms, const char *dir, const char *name)
{
	size_t n = strlen(name);
	if (n > 4 && SDL_strcasecmp(name + n - 4, ".zip") == 0) {
		char path[1200];
		snprintf(path, sizeof path, "%s%s", dir, name);
		unpack_zip(path, roms);
	}
	return SDL_ENUM_CONTINUE;
}

static void unpack_rom_zips(void)
{
	char roms[1100];
	snprintf(roms, sizeof roms, "%s/roms", root_dir);
	SDL_EnumerateDirectory(roms, found_zip, roms);
}

static const char *rom_name(void)
{
	const char *name = host_option("rom", "apple3.rom");
	return name[0] ? name : "apple3.rom";
}

static int have_rom(void)
{
	char path[1200];
	snprintf(path, sizeof path, "%s/roms/%s", root_dir, rom_name());
	return SDL_GetPathInfo(path, NULL);
}

/* No boot ROM: the user is asked for it (MAME's apple3.zip, or the ROM),
   which is copied into the card's roms folder. */
static void ask_for_rom(void)
{
	static const char *const exts[] = {"zip", "rom", "bin", NULL};
	static const SDL_MessageBoxButtonData buttons[] = {
		{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Choose File..."},
		{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Later"},
	};
	SDL_MessageBoxData box;
	char text[1400], dir[1024], path[1024], dest[1200];
	const char *name;
	int button = 0;
	snprintf(text, sizeof text,
	         "BMApple3 needs the Apple III's boot ROM, which can't come with it.\n\n"
	         "Choose MAME's apple3.zip (or apple3.rom, 4096 bytes): it is copied to\n%s/roms",
	         root_dir);
	memset(&box, 0, sizeof box);
	box.flags = SDL_MESSAGEBOX_INFORMATION;
	box.title = "No Boot ROM";
	box.message = text;
	box.numbuttons = 2;
	box.buttons = buttons;
	if (!SDL_ShowMessageBox(&box, &button) || button != 1)
		return;
	SDL_strlcpy(dir, SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS) ? SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS)
	            : root_dir, sizeof dir);
	if (!host_choose_file("Apple III boot ROM", dir, sizeof dir, exts, path, sizeof path))
		return;
	name = strrchr(path, '/');
	name = name ? name + 1 : path;
	/* a ROM under another name is the boot ROM */
	if (SDL_strcasecmp(name + strlen(name) - 4, ".zip") != 0)
		name = rom_name();
	snprintf(dest, sizeof dest, "%s/roms/%s", root_dir, name);
	if (!SDL_CopyFile(path, dest))
		fprintf(stderr, "%s: cannot copy %s: %s\n", APP_NAME, path, SDL_GetError());
	unpack_rom_zips();
}

/* ---- System ----------------------------------------------------------------- */

static void shut_down(void)
{
	host_sound_close();
	SDL_Quit();
}

void host_power_off(void)
{
	shut_down();
	exit(0);
}

/* "Reboot": the program starts again. */
void host_reboot(void)
{
	shut_down();
#ifdef _WIN32
	{
		SDL_Process *p = SDL_CreateProcess((const char *const *) saved_argv, false);
		if (p != NULL)
			SDL_DestroyProcess(p);
	}
#else
	execv(saved_argv[0], saved_argv);
#endif
	exit(0);
}

int host_network_address(char *address, unsigned size)
{
	(void) address;
	(void) size;
	return 0;   /* no web UI on the desktop */
}

void host_network_status(char *text, unsigned size)
{
	snprintf(text, size, "This computer's");
}

struct background {
	void (*fn)(void *);
	void *arg;
};

static int background_thread(void *p)
{
	struct background job = *(struct background *) p;
	SDL_free(p);
	job.fn(job.arg);
	return 0;
}

int host_run_in_background(void (*fn)(void *arg), void *arg)
{
	struct background *job = SDL_malloc(sizeof *job);
	SDL_Thread *thread;
	if (job == NULL)
		return 0;
	job->fn = fn;
	job->arg = arg;
	thread = SDL_CreateThread(background_thread, "background", job);
	if (thread == NULL) {
		SDL_free(job);
		return 0;
	}
	SDL_DetachThread(thread);
	return 1;
}

/* TCP connections: the computer's own sockets; a connection is the socket. */
static void set_nonblocking(sock_t fd)
{
#ifdef _WIN32
	u_long on = 1;
	ioctlsocket(fd, FIONBIO, &on);
#else
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
#endif
#ifdef SO_NOSIGPIPE
	{
		int one = 1;
		setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
	}
#endif
}

static int would_block(void)
{
#ifdef _WIN32
	int e = WSAGetLastError();
	return e == WSAEWOULDBLOCK || e == WSAEINTR;
#else
	return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
#endif
}

int host_tcp_connect(const char *host, const char *port)
{
	struct addrinfo hints, *info = NULL;
	sock_t fd;
	memset(&hints, 0, sizeof hints);
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	if (getaddrinfo(host, port, &hints, &info) != 0 || info == NULL)
		return -2;
	fd = socket(info->ai_family, info->ai_socktype, info->ai_protocol);
	if (fd != (sock_t) -1 && connect(fd, info->ai_addr, (int) info->ai_addrlen) < 0) {
		sock_close(fd);
		fd = (sock_t) -1;
	}
	freeaddrinfo(info);
	if (fd == (sock_t) -1)
		return -1;
	set_nonblocking(fd);
	return (int) fd;
}

int host_tcp_accept(int port)
{
	struct sockaddr_in a;
	int one = 1;
	sock_t fd, c;
	fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd == (sock_t) -1)
		return -1;
	setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (const char *) &one, sizeof one);
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons((unsigned short) port);
	a.sin_addr.s_addr = htonl(INADDR_ANY);
	if (bind(fd, (struct sockaddr *) &a, sizeof a) < 0 || listen(fd, 1) < 0) {
		sock_close(fd);
		return -1;
	}
	c = accept(fd, NULL, NULL);
	sock_close(fd);
	if (c == (sock_t) -1)
		return -1;
	set_nonblocking(c);
	return (int) c;
}

int host_tcp_recv(int connection, void *buffer, unsigned size)
{
	long got = recv((sock_t) connection, buffer, size, 0);
	if (got > 0)
		return (int) got;
	if (got < 0 && would_block())
		return 0;
	return -1;
}

int host_tcp_send(int connection, const void *buffer, unsigned size)
{
	long sent;
	if (size == 0)
		return 0;
#ifdef MSG_NOSIGNAL
	sent = send((sock_t) connection, buffer, size, MSG_NOSIGNAL);
#else
	sent = send((sock_t) connection, buffer, size, 0);
#endif
	if (sent >= 0)
		return (int) sent;
	return would_block() ? 0 : -1;
}

void host_tcp_close(int connection)
{
	if (connection >= 0)
		sock_close((sock_t) connection);
}

int host_wifi_scan(struct host_wifi_ap *aps, int max)
{
	(void) aps;
	(void) max;
	return -1;
}

const char *host_model_name(void)
{
	static char name[64];
	snprintf(name, sizeof name, "%s (SDL %d.%d.%d)", SDL_GetPlatform(),
	         SDL_VERSIONNUM_MAJOR(SDL_GetVersion()), SDL_VERSIONNUM_MINOR(SDL_GetVersion()),
	         SDL_VERSIONNUM_MICRO(SDL_GetVersion()));
	return name;
}

void host_display_size(int *width, int *height)
{
	const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode(SDL_GetPrimaryDisplay());
	*width = mode ? mode->w : 1920;
	*height = mode ? mode->h : 1080;
}

int host_display_match_rate(double fps)
{
	(void) fps;
	return 0;
}

int host_display_caps(void)
{
	return 0;
}

/* The computer keeps its own clock. */
enum host_clock_state host_clock_status(int *minute, unsigned *retry)
{
	*minute = -1;
	*retry = 0;
	return HOST_CLOCK_OFF;
}

void host_clock_sync(void)
{
}

/* ---- Log -------------------------------------------------------------------- */

static int log_destination = HOST_LOG_OFF;
static FILE *log_file;

void host_log(const char *message)
{
	fprintf(stderr, "%s\n", message);
	if (log_file != NULL) {
		fprintf(log_file, "%s\n", message);
		fflush(log_file);
	}
}

int host_log_destination(void)
{
	return log_destination;
}

int host_set_log_destination(int destination)
{
	if (destination == HOST_LOG_FILE && log_file == NULL) {
		char path[1100];
		snprintf(path, sizeof path, "%s/bmapple3.log", root_dir);
		log_file = fopen(path, "a");
		if (log_file == NULL)
			return 0;
	} else if (destination != HOST_LOG_FILE && log_file != NULL) {
		fclose(log_file);
		log_file = NULL;
	}
	log_destination = destination;
	return 1;
}

/* ---- Start ------------------------------------------------------------------ */

static void make_dir(const char *path)
{
#ifdef _WIN32
	_mkdir(path);
#else
	mkdir(path, 0777);
#endif
}

/* The card's folder: root= on the command line, or Documents/BMApple3 */
static void choose_root(void)
{
	int i = find(arg_name, n_args, "root");
	size_t n;
	if (i >= 0) {
		SDL_strlcpy(root_dir, arg_value[i], sizeof root_dir);
	} else {
		const char *docs = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
		if (docs == NULL)
			docs = SDL_GetUserFolder(SDL_FOLDER_HOME);
		snprintf(root_dir, sizeof root_dir, "%s%s", docs ? docs : "./", APP_NAME);
	}
	forward_slashes(root_dir);
	n = strlen(root_dir);
	while (n > 1 && (root_dir[n - 1] == '/' || root_dir[n - 1] == '\\'))
		root_dir[--n] = '\0';
	make_dir(root_dir);
	snprintf(cfg_path, sizeof cfg_path, "%s/bmapple3.cfg", root_dir);
}

int main(int argc, char **argv)
{
	int i;
	saved_argv = argv;
	for (i = 1; i < argc; i++) {
		const char *eq = strchr(argv[i], '=');
		if (eq == NULL || eq == argv[i] || n_args == MAX_OPTS) {
			fprintf(stderr, "usage: %s [name=value ...]  (root=FOLDER: the card's folder)\n",
			        argv[0]);
			return 1;
		}
		snprintf(arg_name[n_args], sizeof arg_name[0], "%.*s", (int) (eq - argv[i]), argv[i]);
		SDL_strlcpy(arg_value[n_args], eq + 1, sizeof arg_value[0]);
		n_args++;
	}
#ifdef _WIN32
	{
		WSADATA wsa;
		WSAStartup(MAKEWORD(2, 2), &wsa);
	}
#endif
	SDL_SetAppMetadata(APP_NAME, NULL, "com.github.jhonnaker1.bmapple3");
	if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
		fprintf(stderr, "%s: SDL: %s\n", APP_NAME, SDL_GetError());
		return 1;
	}
	choose_root();
	load_settings();
	{
		char roms[1100];
		snprintf(roms, sizeof roms, "%s/roms", root_dir);
		make_dir(roms);
	}
	unpack_rom_zips();
	if (!have_rom() && getenv("BMAPPLE3_NO_ASK") == NULL)
		ask_for_rom();
	fprintf(stderr, "%s: the card is %s\n", APP_NAME, root_dir);
	bmapple3_main();
	shut_down();
	return 0;
}
