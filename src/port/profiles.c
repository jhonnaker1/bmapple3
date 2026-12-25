/*
 * profiles.c - profiles: more than one Apple III on the card.
 *
 * A profile is an Apple III with its own settings: its memory, cards and boot
 * ROM, what is in its drives, its serial port, joystick and monitor. Main is
 * the one in the card's root, there without any profiles, whose settings are
 * in bmapple3.cfg with all the others; each of the others has a folder in
 * profiles/:
 *
 *   profiles/<folder>/bmapple3.cfg   the settings it has of its own (keys)
 *   profiles/<folder>/profile.txt    its name (name=...)
 *   profiles/active.txt              the one to start (profile=<folder>)
 *
 * The other settings (video, sound, network) stay in the root's bmapple3.cfg,
 * the same for all of them, and the disk images aren't copied: a profile
 * names them where they are. The settings are read as BMApple3 starts, so
 * changing profile reboots the Pi.
 *
 * The files and what can be done with them are as in BMA800XL's profiles
 * (its src/profiles/, from BMC64's by aminch), BMNeXT's and BMAmiga's.
 *
 * This file is part of BMApple3, a bare metal Apple III emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../host.h"
#include "bmapple3.h"
#include "profiles.h"

#define FOLDER "profiles"
#define ACTIVE_FILE "active.txt"
#define NAME_FILE "profile.txt"
#define SETTINGS_FILE "bmapple3.cfg"

static struct bmapple3_profile running = {PROFILE_MAIN, "Main"};
static char message[120];

const struct bmapple3_profile *bmapple3_profile_running(void)
{
	return &running;
}

const char *bmapple3_profiles_message(void)
{
	return message;
}

static int is_main(const char *id)
{
	return strcmp(id, PROFILE_MAIN) == 0;
}

/* A profile's folder: lower case letters, digits and "-". */
static int valid_id(const char *id)
{
	size_t n = strspn(id, "abcdefghijklmnopqrstuvwxyz0123456789-");
	return n > 0 && n <= PROFILE_ID_MAX && id[n] == '\0';
}

/* FILE of profile ID; Main's are in the card's root. */
static void profile_path(const char *id, const char *file, char *path, size_t size)
{
	char name[sizeof FOLDER + 1 + PROFILE_ID_MAX + 1 + 32];
	if (is_main(id))
		snprintf(name, sizeof name, "%s", file);
	else
		snprintf(name, sizeof name, "%s/%s%s%s", FOLDER, id, file[0] ? "/" : "", file);
	bmapple3_card_path(path, size, "", name);
}

static int file_exists(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

/* ---- The settings ---------------------------------------------------------------- */

/* The settings a profile has of its own. */
static const char *const keys[] = {
	"ram", "rom", "timing", "slot1", "slot2", "slot3", "slot4",
	"disk1", "disk2", "disk3", "disk4", "hd1", "hd2", "write_protect",
	"serial", "joystick", "palette"
};
#define N_KEYS ((int) (sizeof keys / sizeof keys[0]))

/* The running profile's, unless it is Main. */
static char values[N_KEYS][256];   /* as src/options.h */
static int has_value[N_KEYS];

static int find_key(const char *name)
{
	int k;
	for (k = 0; k < N_KEYS; k++)
		if (strcmp(name, keys[k]) == 0)
			return k;
	return -1;
}

const char *bmapple3_option(const char *name, const char *default_value)
{
	int k = is_main(running.id) ? -1 : find_key(name);
	if (k < 0)
		return host_option(name, default_value);
	return has_value[k] ? values[k] : default_value;
}

int bmapple3_option_int(const char *name, int default_value)
{
	const char *value = bmapple3_option(name, NULL);
	return value != NULL && *value != '\0' ? atoi(value) : default_value;
}

/* ---- Small files of name=value lines ----------------------------------------- */

/* LINE as a name and its value, trimmed; FALSE if it isn't name=value. */
static int parse_pair(char *line, char **name, char **value)
{
	char *p = line + strspn(line, " \t"), *eq = strchr(p, '='), *end;
	if (*p == '#' || eq == NULL)
		return FALSE;
	for (end = eq; end > p && strchr(" \t", end[-1]) != NULL; end--)
		;
	*end = '\0';
	*name = p;
	p = eq + 1 + strspn(eq + 1, " \t");
	for (end = p + strlen(p); end > p && strchr(" \t\r\n", end[-1]) != NULL; end--)
		;
	*end = '\0';
	*value = p;
	return TRUE;
}

/* The next name=value line of F; FALSE at its end. */
static int read_pair(FILE *f, char *line, size_t size, char **name, char **value)
{
	while (fgets(line, (int) size, f) != NULL)
		if (parse_pair(line, name, value))
			return TRUE;
	return FALSE;
}

/* A file is replaced by taking it away and giving the new one its name
   (FatFs doesn't rename over a file): if the power went in between, the new
   one is there under its temporary name. */
static FILE *open_pairs(const char *path)
{
	char temp[600];
	if (!file_exists(path)) {
		snprintf(temp, sizeof temp, "%s.new", path);
		if (file_exists(temp))
			rename(temp, path);
	}
	return fopen(path, "r");
}

static int read_value(const char *path, const char *key, char *value, size_t size)
{
	char line[320], *name, *v;
	int found = FALSE;
	FILE *f = open_pairs(path);
	if (f == NULL)
		return FALSE;
	while (read_pair(f, line, sizeof line, &name, &v))
		if (strcmp(name, key) == 0) {
			snprintf(value, size, "%s", v);
			found = TRUE;
		}
	fclose(f);
	return found;
}

/* A new file with N pairs (those without a value left out), put in place of
   the old one once it is whole. */
static int write_pairs(const char *path, const char *const names[], const char *const v[], int n)
{
	char temp[600];
	FILE *f;
	int ok = TRUE, i;
	snprintf(temp, sizeof temp, "%s.new", path);
	f = fopen(temp, "w");
	if (f == NULL)
		return FALSE;
	for (i = 0; i < n; i++)
		if (v[i] != NULL)
			ok = fprintf(f, "%s=%s\n", names[i], v[i]) > 0 && ok;
	ok = fclose(f) == 0 && ok;
	if (!ok) {
		unlink(temp);
		return FALSE;
	}
	unlink(path);
	return rename(temp, path) == 0;
}

static int write_value(const char *path, const char *key, const char *value)
{
	return write_pairs(path, &key, &value, 1);
}

static int write_active(const char *id)
{
	char path[512];
	bmapple3_card_path(path, sizeof path, "", FOLDER);
	mkdir(path, 0777);
	bmapple3_card_path(path, sizeof path, FOLDER, ACTIVE_FILE);
	return write_value(path, "profile", id);
}

/* The machine's settings as they are now, into profile ID's file. */
static int write_settings(const char *id)
{
	static char now[N_KEYS][256];
	const char *v[N_KEYS];
	char path[512];
	int k;
	for (k = 0; k < N_KEYS; k++) {
		const char *value = bmapple3_option(keys[k], NULL);
		v[k] = value != NULL ? now[k] : NULL;
		if (value != NULL)
			snprintf(now[k], sizeof now[k], "%s", value);
	}
	profile_path(id, SETTINGS_FILE, path, sizeof path);
	return write_pairs(path, keys, v, N_KEYS);
}

static int read_settings(const char *id)
{
	char path[512], line[320], *name, *v;
	FILE *f;
	profile_path(id, SETTINGS_FILE, path, sizeof path);
	f = open_pairs(path);
	if (f == NULL)
		return FALSE;
	memset(has_value, 0, sizeof has_value);
	while (read_pair(f, line, sizeof line, &name, &v)) {
		int k = find_key(name);
		if (k < 0)
			continue;
		snprintf(values[k], sizeof values[k], "%s", v);
		has_value[k] = TRUE;
	}
	fclose(f);
	return TRUE;
}

int bmapple3_option_save(const char *name, const char *value)
{
	int k = is_main(running.id) ? -1 : find_key(name);
	if (k < 0)
		return host_option_set(name, value) && host_options_save();
	if (strlen(value) >= sizeof values[k])
		return FALSE;
	/* VALUE may be the setting itself. */
	memmove(values[k], value, strlen(value) + 1);
	has_value[k] = TRUE;
	return write_settings(running.id);
}

/* ---- The list ------------------------------------------------------------------ */

/* Printable ASCII, without spaces at the ends. */
static int valid_name(const char *name, char *why, size_t size)
{
	size_t n = strlen(name), i;
	for (i = 0; i < n; i++)
		if ((unsigned char) name[i] < ' ' || (unsigned char) name[i] > '~')
			break;
	if (n == 0 || n > PROFILE_NAME_MAX || i < n || name[0] == ' ' || name[n - 1] == ' ') {
		snprintf(why, size, "A profile's name is 1 to %d plain letters, digits and signs.",
		         PROFILE_NAME_MAX);
		return FALSE;
	}
	return TRUE;
}

static int read_profile(const char *id, struct bmapple3_profile *p)
{
	char path[512], ignored[8];
	if (!valid_id(id))
		return FALSE;
	snprintf(p->id, sizeof p->id, "%s", id);
	if (is_main(id)) {
		strcpy(p->name, "Main");
		return TRUE;
	}
	profile_path(id, NAME_FILE, path, sizeof path);
	return read_value(path, "name", p->name, sizeof p->name)
	       && valid_name(p->name, ignored, sizeof ignored);
}

static int by_name(const void *a, const void *b)
{
	const struct bmapple3_profile *x = a, *y = b;
	int order = strcasecmp(x->name, y->name);
	return order != 0 ? order : strcmp(x->id, y->id);
}

int bmapple3_profiles_list(struct bmapple3_profile list[PROFILES_MAX])
{
	char path[512];
	struct dirent *e;
	DIR *dir;
	int n = 1;
	read_profile(PROFILE_MAIN, &list[0]);
	bmapple3_card_path(path, sizeof path, "", FOLDER);
	dir = opendir(path);
	if (dir == NULL)
		return n;
	while (n < PROFILES_MAX && (e = readdir(dir)) != NULL)
		if (!is_main(e->d_name) && read_profile(e->d_name, &list[n]))
			n++;
	closedir(dir);
	qsort(list + 1, n - 1, sizeof list[0], by_name);
	return n;
}

static void add_disk(struct bmapple3_profile_summary *s, const char *drive, const char *image)
{
	const char *slash = strrchr(image, '/');
	if (image[0] == '\0' || s->disks >= PROFILE_DISKS_MAX)
		return;
	snprintf(s->disk[s->disks].drive, sizeof s->disk[0].drive, "%s", drive);
	snprintf(s->disk[s->disks].image, sizeof s->disk[0].image, "%.127s",
	         slash ? slash + 1 : image);
	s->disks++;
}

/* From the profile's settings file, the running one's too: each change is
   saved as it is made. */
void bmapple3_profile_summary(const char *id, struct bmapple3_profile_summary *s)
{
	static char v[N_KEYS][256];
	char path[512], line[320], *name, *value, drive[8];
	int ram, k;
	FILE *f;
	memset(s, 0, sizeof *s);
	memset(v, 0, sizeof v);
	profile_path(id, SETTINGS_FILE, path, sizeof path);
	f = open_pairs(path);
	if (f != NULL) {
		while (read_pair(f, line, sizeof line, &name, &value))
			if ((k = find_key(name)) >= 0)
				snprintf(v[k], sizeof v[k], "%s", value);
		fclose(f);
	}
	ram = atoi(v[find_key("ram")]);
	snprintf(s->machine, sizeof s->machine, "Apple III, %dK", ram == 128 || ram == 512 ? ram : 256);
	for (k = 1; k <= 4; k++) {
		char key[8];
		int card;
		snprintf(key, sizeof key, "slot%d", k);
		card = bmapple3_card_named(v[find_key(key)]);
		if (card > 0) {
			/* "Grafex-32 (graphics, F10)" without what it is for */
			const char *title = bmapple3_card_title(card), *end = strstr(title, " (");
			snprintf(s->tag[s->tags++], sizeof s->tag[0], "%.*s",
			         end ? (int) (end - title) : (int) strlen(title), title);
		}
	}
	for (k = 1; k <= BMAPPLE3_DRIVES; k++) {
		snprintf(line, sizeof line, "disk%d", k);
		snprintf(drive, sizeof drive, ".D%d", k);
		add_disk(s, drive, v[find_key(line)]);
	}
	for (k = 1; k <= BMAPPLE3_HARD_DISKS; k++) {
		snprintf(line, sizeof line, "hd%d", k);
		snprintf(drive, sizeof drive, "Hard %d", k);
		add_disk(s, drive, v[find_key(line)]);
	}
}

/* ---- Starting and changing ------------------------------------------------------ */

void bmapple3_profiles_start(void)
{
	char path[512], id[PROFILE_ID_MAX + 2];
	struct bmapple3_profile p;
	bmapple3_card_path(path, sizeof path, FOLDER, ACTIVE_FILE);
	if (read_value(path, "profile", id, sizeof id) && !is_main(id)) {
		if (read_profile(id, &p) && read_settings(id)) {
			running = p;
		} else {
			snprintf(message, sizeof message, "Profile %s can't be read: started Main", id);
			printf("BMApple3: %s\n", message);
		}
	}
	printf("BMApple3: profile %s\n", running.name);
}

static int cannot_write(char *why, size_t size)
{
	snprintf(why, size, "The SD card can't be written to.");
	return FALSE;
}

static int no_such_profile(char *why, size_t size)
{
	snprintf(why, size, "There is no such profile.");
	return FALSE;
}

/* PATH is there, if only as the new one of a file being replaced. */
static int has_settings(const char *path)
{
	FILE *f = open_pairs(path);
	if (f == NULL)
		return FALSE;
	fclose(f);
	return TRUE;
}

int bmapple3_profile_switch(const char *id, char *why, size_t size)
{
	char path[512];
	struct bmapple3_profile p;
	if (strcmp(id, running.id) == 0) {
		snprintf(why, size, "%s is already running.", running.name);
		return FALSE;
	}
	if (!read_profile(id, &p))
		return no_such_profile(why, size);
	profile_path(id, SETTINGS_FILE, path, sizeof path);
	if (!is_main(id) && !has_settings(path)) {
		snprintf(why, size, "%s has no settings (bmapple3.cfg).", p.name);
		return FALSE;
	}
	if (!write_active(id))
		return cannot_write(why, size);
	printf("BMApple3: to profile %s\n", p.name);
	return TRUE;
}

/* A folder for NAME that isn't there yet, as "business-basic" or
   "business-basic-2". */
static int new_id(const char *name, char id[PROFILE_ID_MAX + 1])
{
	char base[PROFILE_ID_MAX + 1], path[512];
	struct stat st;
	int n = 0, i;
	for (; *name != '\0' && n < PROFILE_ID_MAX - 3; name++) {
		if (*name >= 'A' && *name <= 'Z')
			base[n++] = *name - 'A' + 'a';
		else if ((*name >= 'a' && *name <= 'z') || (*name >= '0' && *name <= '9'))
			base[n++] = *name;
		else if (n > 0 && base[n - 1] != '-')
			base[n++] = '-';
	}
	while (n > 0 && base[n - 1] == '-')
		n--;
	base[n] = '\0';
	if (n == 0)
		strcpy(base, "profile");
	for (i = 1; i < 100; i++) {
		if (i == 1)
			snprintf(id, PROFILE_ID_MAX + 1, "%s", base);
		else
			snprintf(id, PROFILE_ID_MAX + 1, "%.*s-%d", PROFILE_ID_MAX - 3, base, i);
		profile_path(id, "", path, sizeof path);
		if (!is_main(id) && stat(path, &st) != 0)
			return TRUE;
	}
	return FALSE;
}

static void remove_files(const char *id)
{
	static const char *const files[] = {SETTINGS_FILE, NAME_FILE};
	static const char *const ends[] = {"", ".bak", ".new"};
	char path[512], name[40];
	unsigned i, k;
	for (i = 0; i < sizeof files / sizeof files[0]; i++)
		for (k = 0; k < sizeof ends / sizeof ends[0]; k++) {
			snprintf(name, sizeof name, "%s%s", files[i], ends[k]);
			profile_path(id, name, path, sizeof path);
			unlink(path);
		}
	/* The folder stays if there is something else in it. */
	profile_path(id, "", path, sizeof path);
	rmdir(path);
}

/* Makes the folder and files of a new profile called NAME, with the settings
   as they are: its id in ID. */
static int make_profile(const char *name, char id[PROFILE_ID_MAX + 1], char *why, size_t size)
{
	char path[512];
	bmapple3_card_path(path, sizeof path, "", FOLDER);
	mkdir(path, 0777);
	if (!new_id(name, id))
		return cannot_write(why, size);
	profile_path(id, "", path, sizeof path);
	if (mkdir(path, 0777) != 0)
		return cannot_write(why, size);
	profile_path(id, NAME_FILE, path, sizeof path);
	if (!write_value(path, "name", name) || !write_settings(id)) {
		remove_files(id);
		return cannot_write(why, size);
	}
	return TRUE;
}

int bmapple3_profile_create(const char *name, char *why, size_t size)
{
	struct bmapple3_profile p;
	if (!valid_name(name, why, size))
		return FALSE;
	snprintf(p.name, sizeof p.name, "%s", name);
	if (!make_profile(name, p.id, why, size))
		return FALSE;
	if (!read_settings(p.id) || !write_active(p.id)) {
		remove_files(p.id);
		/* The running one's settings again, if they were replaced. */
		if (!is_main(running.id))
			read_settings(running.id);
		return cannot_write(why, size);
	}
	running = p;
	printf("BMApple3: new profile %s\n", p.name);
	return TRUE;
}

int bmapple3_profile_rename(const char *id, const char *name, char *why, size_t size)
{
	struct bmapple3_profile p;
	char path[512];
	if (is_main(id)) {
		snprintf(why, size, "Main keeps its name.");
		return FALSE;
	}
	if (!read_profile(id, &p))
		return no_such_profile(why, size);
	if (!valid_name(name, why, size))
		return FALSE;
	profile_path(id, NAME_FILE, path, sizeof path);
	if (!write_value(path, "name", name))
		return cannot_write(why, size);
	if (strcmp(id, running.id) == 0)
		snprintf(running.name, sizeof running.name, "%s", name);
	return TRUE;
}

int bmapple3_profile_delete(const char *id, char *why, size_t size)
{
	struct bmapple3_profile p;
	if (is_main(id) || strcmp(id, running.id) == 0) {
		snprintf(why, size, is_main(id) ? "Main can't be deleted."
		                                : "The running profile can't be deleted.");
		return FALSE;
	}
	if (!read_profile(id, &p))
		return no_such_profile(why, size);
	remove_files(id);
	if (read_profile(id, &p))
		return cannot_write(why, size);
	printf("BMApple3: deleted profile %s\n", id);
	return TRUE;
}
