#
# ti99sim.mk - the ti99sim sources BMTI994A builds.
#
# These come unmodified from the third_party/ti99sim submodule (TI-99/Sim
# 0.16.0 by Marc Rousseau). The list is ti99sim's own src/core/Makefile,
# without its SDL front end (src/sdl/) or its text console (src/console/):
# BMTI994A's front end is in src/port/ instead (TI99SIM_PORT_SRCS).
#
# One of ti99sim's files is not used: src/core/support.cpp finds
# ti99sim's files in ~/.ti99sim and its install folder, lists folders with
# std::filesystem (which the Arm toolchain's C++ library can't do: it has no
# directory listing for a bare metal system) and computes SHA-1s with
# OpenSSL. ti_support.cpp has the same functions, for the SD card's
# folders, with a SHA-1 of its own. roms_make.cpp does on the Pi what
# ti99sim's convert-ctg program (src/util/) does. stateobject.cpp is built
# by ti_stateobject.cpp, which includes it.
#
# When updating ti99sim, check src/core/Makefile for added or removed files
# (see docs/UPDATING.md).
#

TI99SIM_CORE_SRCS = \
	cBaseObject.cpp \
	bitstream.cpp \
	cartridge.cpp \
	cf7+.cpp \
	compress.cpp \
	decode-fm.cpp \
	decode-mfm.cpp \
	decode-lzw.cpp \
	encode-fm.cpp \
	encode-mfm.cpp \
	device.cpp \
	device-support.cpp \
	disassemble.cpp \
	disk-sector.cpp \
	disk-track.cpp \
	disk-image.cpp \
	disk-media.cpp \
	disk-serializer.cpp \
	disk-serializer-anadisk.cpp \
	disk-serializer-cf7+.cpp \
	disk-serializer-hfe.cpp \
	disk-serializer-pc99.cpp \
	disk-serializer-v9t9.cpp \
	file-system.cpp \
	file-system-arc.cpp \
	file-system-disk.cpp \
	file-system-pseudo.cpp \
	fileio.cpp \
	encode-lzw.cpp \
	opcodes.cpp \
	option.cpp \
	ti-disk.cpp \
	ti-pcard.cpp \
	ti994a.cpp \
	ti994a-gk.cpp \
	tms5220.cpp \
	tms9900.cpp \
	tms9901.cpp \
	tms9918a.cpp \
	tms9919.cpp

# BMTI994A's front end: C++, with ti99sim's headers.
TI99SIM_PORT_CXX_SRCS = \
	keymap.cpp \
	machine.cpp \
	roms_make.cpp \
	ti_stateobject.cpp \
	ti_support.cpp \
	vdp_render.cpp

# BMTI994A's front end: C.
TI99SIM_PORT_SRCS = \
	audio.c \
	input.c \
	roms.c \
	screen.c \
	statusbar.c

# The compiler options ti99sim's build gives its sources (rules.mak):
# C++20, exceptions (the disk and state code throws), char unsigned. Its
# own warnings are left alone (-w): the sources are kept as they are.
# ti99sim's include/platform.hpp takes any GCC to be Linux (OS_LINUX);
# compat/ has the <endian.h> newlib and macOS don't have, and the headers
# some files count on (compat/ti99sim_prefix.h). The paths are from the
# root of the repository, or from TI99SIM_ROOT.
TI99SIM_ROOT ?= .
TI99SIM_CXXFLAGS = -std=c++20 -fexceptions -frtti -funsigned-char -fno-strict-aliasing -w \
                   -include $(TI99SIM_ROOT)/src/port/compat/ti99sim_prefix.h
