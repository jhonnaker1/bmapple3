#
# Builds the PC test harness for the emulator port (see host_sim.c).
#
#   make -C tools/hostsim
#   tools/hostsim/run_tests.sh
#

ROOT := ../..
TI99SIM_ROOT := $(ROOT)
TI99SIM := $(ROOT)/third_party/ti99sim
include $(ROOT)/src/port/ti99sim.mk

CC ?= cc
CXX ?= c++
OUT := build

CFLAGS = -O2 -g -DBMTI994A_HOST_LIBC
TI99SIM_FLAGS = $(CFLAGS) $(TI99SIM_CXXFLAGS) -I $(ROOT)/src/port/compat \
                -I $(TI99SIM)/include -I $(ROOT)/src/port

PORT_SRCS = platform.c menu.c osd.c fswrap.c usbsticks.c $(TI99SIM_PORT_SRCS)

OBJS := $(addprefix $(OUT)/ti99sim/,$(TI99SIM_CORE_SRCS:.cpp=.o)) \
        $(addprefix $(OUT)/port/,$(PORT_SRCS:.c=.o) $(TI99SIM_PORT_CXX_SRCS:.cpp=.o)) \
        $(OUT)/host_sim.o $(OUT)/live.o

all: $(OUT)/bmti994a_sim

$(OUT)/bmti994a_sim: $(OBJS)
	$(CXX) -o $@ $(OBJS) -lm -lpthread

$(OUT)/ti99sim/%.o: $(TI99SIM)/src/core/%.cpp
	@mkdir -p $(dir $@)
	@$(CXX) $(TI99SIM_FLAGS) -c -o $@ $<

$(OUT)/port/%.o: $(ROOT)/src/port/%.cpp $(ROOT)/src/port/bmti994a.h $(ROOT)/src/port/ti_machine.h
	@mkdir -p $(dir $@)
	$(CXX) $(TI99SIM_FLAGS) -c -o $@ $<

$(OUT)/port/%.o: $(ROOT)/src/port/%.c $(ROOT)/src/port/bmti994a.h \
                 $(ROOT)/src/port/osd.h $(ROOT)/src/port/ti_machine.h $(ROOT)/src/host.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -std=gnu11 -I $(ROOT)/src/port \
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
