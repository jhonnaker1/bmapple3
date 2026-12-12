#
# The Apple III core (src/apple3) and the parts of GSSquared it is built
# on (third_party/gssquared), for the Pi's Makefile and the PC simulator's.
# Set A3_ROOT to the repository's top folder first.
#

A3_SRCS = \
	src/apple3/apple3.cpp \
	src/apple3/a3_cpu.cpp \
	src/apple3/a3disk.cpp \
	src/apple3/a3card.cpp \
	src/apple3/ay8910.cpp \
	src/apple3/m68705.cpp \
	src/apple3/upd7220.cpp \
	src/apple3/a3acia.cpp \
	src/apple3/via6522.cpp \
	third_party/gssquared/src/util/woz.cpp \
	third_party/gssquared/src/util/woz_nibblizer.cpp \
	third_party/gssquared/src/util/woz_nibblizer_525.cpp

A3_C_SRCS = third_party/z80/z80.c

A3_PORT_SRCS = \
	audio.c \
	input.c \
	serial.c \
	roms.c \
	screen.c

A3_ROOT ?= .
A3_CXXFLAGS = -std=gnu++20 -I $(A3_ROOT)/src/apple3 -I $(A3_ROOT)/src/apple3/shim \
              -I $(A3_ROOT)/third_party/gssquared/src -I $(A3_ROOT)/third_party/z80
A3_HEADERS = $(wildcard $(A3_ROOT)/src/apple3/*.h) $(A3_ROOT)/src/apple3/shim/cpu.hpp \
             $(A3_ROOT)/src/apple3/shim/NClock.hpp \
             $(A3_ROOT)/third_party/gssquared/src/cpus/base_6502.cpp \
             $(A3_ROOT)/third_party/gssquared/src/cpus/cpu_traits.hpp
