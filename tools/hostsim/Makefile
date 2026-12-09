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
PORT_SRCS = platform.c menu.c osd.c fswrap.c usbsticks.c $(A3_PORT_SRCS)

OBJS := $(addprefix $(OUT)/a3/,$(notdir $(A3_SRCS:.cpp=.o))) $(OUT)/a3/z80.o \
        $(addprefix $(OUT)/port/,$(PORT_SRCS:.c=.o)) \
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

$(OUT)/port/%.o: $(ROOT)/src/port/%.c $(ROOT)/src/port/bmapple3.h \
                 $(ROOT)/src/port/osd.h $(ROOT)/src/apple3/a3core.h $(ROOT)/src/host.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -std=gnu11 -I $(ROOT)/src/port -I $(ROOT)/src/apple3 \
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
