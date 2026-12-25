/*
 * profiles.h - profiles: more than one Apple III on the card (profiles.c).
 *
 * This file is part of BMApple3, a bare metal Apple III emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMAPPLE3_PROFILES_H_
#define BMAPPLE3_PROFILES_H_

#include <stddef.h>

#define PROFILE_MAIN "main"
#define PROFILE_ID_MAX 32
#define PROFILE_NAME_MAX 32
#define PROFILES_MAX 64

struct bmapple3_profile {
	char id[PROFILE_ID_MAX + 1];      /* its folder in profiles/, or "main" */
	char name[PROFILE_NAME_MAX + 1];
};

/* What a profile sets up. */
#define PROFILE_DISKS_MAX 6        /* four drives, two hard disks */
#define PROFILE_TAGS_MAX 4         /* its cards */
struct bmapple3_profile_summary {
	char machine[24];                 /* "Apple III, 256K" */
	int tags;
	char tag[PROFILE_TAGS_MAX][24];   /* "ThunderClock Plus" */
	int disks;
	struct {
		char drive[8];                /* ".D1" */
		char image[128];              /* its name, without the folder */
	} disk[PROFILE_DISKS_MAX];
};

/* The settings, in place of host_option() and the others (host.h): the
   Apple III's own (the list is in profiles.c) are the running profile's, all
   the others the card's bmapple3.cfg's. */
const char *bmapple3_option(const char *name, const char *default_value);
int bmapple3_option_int(const char *name, int default_value);
/* Changes a setting and saves it. FALSE if it can't be. */
int bmapple3_option_save(const char *name, const char *value);

/* At boot, before any of the settings are used: the profile to start with. */
void bmapple3_profiles_start(void);
/* Something to tell about it ("" if not): the one chosen couldn't be used. */
const char *bmapple3_profiles_message(void);

const struct bmapple3_profile *bmapple3_profile_running(void);
/* Main, then the others by name. Returns how many. */
int bmapple3_profiles_list(struct bmapple3_profile list[PROFILES_MAX]);
void bmapple3_profile_summary(const char *id, struct bmapple3_profile_summary *s);

/* Each FALSE if it can't be done, with the reason in WHY. */

/* ID's Apple III is the one from the next reboot, which is the caller's to ask
   for (bmapple3_request_power()). */
int bmapple3_profile_switch(const char *id, char *why, size_t size);
/* A new profile with the settings as they are, which the Apple III goes on
   running as. */
int bmapple3_profile_create(const char *name, char *why, size_t size);
int bmapple3_profile_rename(const char *id, const char *name, char *why, size_t size);
int bmapple3_profile_delete(const char *id, char *why, size_t size);

#endif /* BMAPPLE3_PROFILES_H_ */
