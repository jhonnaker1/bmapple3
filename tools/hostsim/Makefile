#
# Builds the PC test harness for the emulator port (see host_sim.c).
#
#   make -C tools/hostsim
#   tools/hostsim/run_tests.sh
#

ROOT := ../..
A3_ROOT := $(ROOT)
include $(ROOT)/src/apple3/apple3.mk

CC ?= cc
CXX ?= c++
OUT := build

CFLAGS = -O2 -g -DBMAPPLE3_HOST_LIBC
PORT_SRCS = platform.c menu.c osd.c fswrap.c usbsticks.c videomode.c screen_capture.c \
            webjob.c media.c profiles.c $(A3_PORT_SRCS)
ZLIB := $(ROOT)/third_party/zlib
include $(ROOT)/src/port/zlib.mk

# The updater (src/update/), with the card's files in the test's folder.
UPDATE_SRCS := update_boot.c update_view.c update_host.c update_apply.c update_plan.c \
               update_manifest.c update_zip.c update_hash.c

OBJS := $(addprefix $(OUT)/a3/,$(notdir $(A3_SRCS:.cpp=.o))) $(OUT)/a3/z80.o \
        $(addprefix $(OUT)/port/,$(PORT_SRCS:.c=.o)) \
        $(addprefix $(OUT)/zlib/,$(ZLIB_SRCS:.c=.o)) \
        $(addprefix $(OUT)/update/,$(UPDATE_SRCS:.c=.o) sd_fs_posix.o sd_fs_file.o) \
        $(OUT)/host_sim.o $(OUT)/live.o

vpath %.cpp $(ROOT)/src/apple3 $(ROOT)/third_party/gssquared/src/util

all: $(OUT)/bmapple3_sim

$(OUT)/bmapple3_sim: $(OBJS)
	$(CXX) -o $@ $(OBJS) -lm -lpthread

$(OUT)/a3/%.o: %.cpp $(A3_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) $(CFLAGS) $(A3_CXXFLAGS) -c -o $@ $<

$(OUT)/a3/z80.o: $(ROOT)/third_party/z80/z80.c $(ROOT)/third_party/z80/z80.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -std=gnu11 -w -c -o $@ $<

$(OUT)/zlib/%.o: $(ZLIB)/%.c
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) $(ZLIB_CFLAGS) -c -o $@ $<

$(OUT)/port/%.o: $(ROOT)/src/port/%.c $(wildcard $(ROOT)/src/port/*.h) \
                 $(ROOT)/src/apple3/a3core.h $(ROOT)/src/host.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -std=gnu11 -I $(ROOT)/src/port -I $(ROOT)/src/apple3 -I $(ZLIB) \
	      -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -c -o $@ $<

UPDATE_HEADERS := $(wildcard $(ROOT)/src/update/*.h) $(ROOT)/src/sdcard/sd_fs.h \
                  $(ROOT)/src/host.h $(ROOT)/src/port/bmapple3.h
$(OUT)/update/%.o: $(ROOT)/src/update/%.c $(UPDATE_HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -std=gnu11 -I $(ZLIB) -Wall -Wextra -c -o $@ $<

$(OUT)/update/sd_fs_posix.o: $(ROOT)/tools/sdcard/sd_fs_posix.c $(UPDATE_HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -Wextra -c -o $@ $<

$(OUT)/update/sd_fs_file.o: $(ROOT)/src/sdcard/sd_fs_file.c $(UPDATE_HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -Wextra -c -o $@ $<

$(OUT)/host_sim.o: host_sim.c live.h $(ROOT)/src/host.h $(wildcard $(ROOT)/src/port/*.h)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -c -o $@ $<

$(OUT)/live.o: live.c live.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -Wextra -DLIVE_HTML=\"$(abspath live.html)\" -c -o $@ $<

clean:
	rm -rf $(OUT)

.PHONY: all clean
