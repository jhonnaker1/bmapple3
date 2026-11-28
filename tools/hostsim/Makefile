#
# Builds the PC test harness for the emulator port (see host_sim.c).
#
#   make -C tools/hostsim
#   tools/hostsim/run_tests.sh
#

ROOT := ../..
SDLTRS_ROOT := $(ROOT)
SDLTRS := $(ROOT)/third_party/sdltrs/src
include $(ROOT)/src/port/sdltrs.mk

CC ?= cc
CXX ?= c++
OUT := build

CFLAGS = -O2 -g -DBMTRS80_HOST_LIBC
PORT_SRCS = platform.c menu.c osd.c fswrap.c usbsticks.c $(SDLTRS_PORT_SRCS)

OBJS := $(addprefix $(OUT)/sdltrs/,$(SDLTRS_SRCS:.c=.o)) \
        $(addprefix $(OUT)/port/,$(PORT_SRCS:.c=.o)) \
        $(OUT)/host_sim.o $(OUT)/live.o

all: $(OUT)/bmtrs80_sim

$(OUT)/bmtrs80_sim: $(OBJS)
	$(CC) -o $@ $(OBJS) -lm -lpthread

$(OUT)/sdltrs/%.o: $(SDLTRS)/%.c $(ROOT)/src/port/compat/SDL.h
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) $(SDLTRS_CFLAGS) -c -o $@ $<

$(OUT)/port/%.o: $(ROOT)/src/port/%.c $(ROOT)/src/port/bmtrs80.h \
                 $(ROOT)/src/port/osd.h $(ROOT)/src/port/compat/SDL.h $(ROOT)/src/host.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -std=gnu11 -I $(ROOT)/src/port -I $(ROOT)/src/port/compat -I $(SDLTRS) \
	      -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -c -o $@ $<

$(OUT)/host_sim.o: host_sim.c live.h $(ROOT)/src/host.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -c -o $@ $<

$(OUT)/live.o: live.c live.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -Wextra -DLIVE_HTML=\"$(abspath live.html)\" -c -o $@ $<

clean:
	rm -rf $(OUT)

.PHONY: all clean
