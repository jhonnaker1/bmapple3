#
# BMApple3 for the desktop (macOS, Windows, Linux) on SDL3:
#
#   cmake -S src/desktop -B build-desktop -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-desktop
#
# The Apple III core and the port are the Pi's (src/apple3, src/port);
# host_sdl.c stands in for the Circle kernel.
#

cmake_minimum_required(VERSION 3.20)
project(BMApple3 C CXX)

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
file(READ ${ROOT}/VERSION BMAPPLE3_VERSION)
string(STRIP "${BMAPPLE3_VERSION}" BMAPPLE3_VERSION)

find_package(SDL3 REQUIRED CONFIG)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_EXTENSIONS ON)

set(CORE_SOURCES
	${ROOT}/src/apple3/apple3.cpp
	${ROOT}/src/apple3/a3_cpu.cpp
	${ROOT}/src/apple3/a3disk.cpp
	${ROOT}/src/apple3/a3card.cpp
	${ROOT}/src/apple3/ay8910.cpp
	${ROOT}/src/apple3/m68705.cpp
	${ROOT}/src/apple3/upd7220.cpp
	${ROOT}/src/apple3/a3acia.cpp
	${ROOT}/src/apple3/via6522.cpp
	${ROOT}/third_party/gssquared/src/util/woz.cpp
	${ROOT}/third_party/gssquared/src/util/woz_nibblizer.cpp
	${ROOT}/third_party/gssquared/src/util/woz_nibblizer_525.cpp
	${ROOT}/third_party/z80/z80.c)

set(PORT_SOURCES
	${ROOT}/src/port/platform.c
	${ROOT}/src/port/menu.c
	${ROOT}/src/port/osd.c
	${ROOT}/src/port/usbsticks.c
	${ROOT}/src/port/audio.c
	${ROOT}/src/port/input.c
	${ROOT}/src/port/serial.c
	${ROOT}/src/port/roms.c
	${ROOT}/src/port/screen.c)

add_executable(bmapple3 WIN32 MACOSX_BUNDLE
	host_sdl.c ${PORT_SOURCES} ${CORE_SOURCES})

target_compile_definitions(bmapple3 PRIVATE BMAPPLE3_HOST_LIBC BMAPPLE3_DESKTOP
	BMAPPLE3_VERSION="${BMAPPLE3_VERSION}")
target_include_directories(bmapple3 PRIVATE
	${ROOT}/src/port ${ROOT}/src/apple3 ${ROOT}/src/apple3/shim
	${ROOT}/third_party/gssquared/src ${ROOT}/third_party/z80)
target_link_libraries(bmapple3 PRIVATE SDL3::SDL3)
if(WIN32)
	target_link_libraries(bmapple3 PRIVATE ws2_32)
endif()

# The Z80 core is someone else's: no warnings from it
set_source_files_properties(${ROOT}/third_party/z80/z80.c PROPERTIES COMPILE_OPTIONS "-w")

set_target_properties(bmapple3 PROPERTIES
	OUTPUT_NAME BMApple3
	MACOSX_BUNDLE_BUNDLE_NAME BMApple3
	MACOSX_BUNDLE_GUI_IDENTIFIER com.github.jhonnaker1.bmapple3
	MACOSX_BUNDLE_BUNDLE_VERSION ${BMAPPLE3_VERSION}
	MACOSX_BUNDLE_SHORT_VERSION_STRING ${BMAPPLE3_VERSION})
