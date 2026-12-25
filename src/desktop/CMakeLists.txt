#
# BMApple3 for the desktop (macOS, Windows, Linux) on SDL3:
#
#   cmake -S src/desktop -B build-desktop -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-desktop
#
# With -DBMAPPLE3_VENDORED_SDL=ON, SDL3 is downloaded and built into the
# program (no SDL3 to install, nothing to ship beside it): the release
# builds use it. Windows is built with MinGW-w64 (mingw-w64-x86_64.cmake to
# cross-compile).
#
# The Apple III core and the port are the Pi's (src/apple3, src/port);
# host_sdl.c stands in for the Circle kernel.
#

cmake_minimum_required(VERSION 3.20)
project(BMApple3 C CXX)

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
file(READ ${ROOT}/VERSION BMAPPLE3_VERSION)
string(STRIP "${BMAPPLE3_VERSION}" BMAPPLE3_VERSION)

option(BMAPPLE3_VENDORED_SDL "Build SDL3 from source into the program" OFF)
if(BMAPPLE3_VENDORED_SDL)
	include(FetchContent)
	set(SDL_SHARED OFF CACHE BOOL "" FORCE)
	set(SDL_STATIC ON CACHE BOOL "" FORCE)
	set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
	set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
	set(SDL_HIDAPI_LIBUSB OFF CACHE BOOL "" FORCE)
	FetchContent_Declare(SDL3
		URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
		DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
	FetchContent_MakeAvailable(SDL3)
else()
	find_package(SDL3 REQUIRED CONFIG)
endif()

# miniz (MIT): MAME's ROM zips
include(FetchContent)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_FUZZERS OFF CACHE BOOL "" FORCE)
set(BUILD_NO_STDIO OFF CACHE BOOL "" FORCE)
FetchContent_Declare(miniz
	URL https://github.com/richgel999/miniz/archive/refs/tags/3.1.2.tar.gz
	DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(miniz)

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
	${ROOT}/src/port/screen.c
	${ROOT}/src/port/screen_capture.c
	${ROOT}/src/port/webjob.c
	${ROOT}/src/port/media.c
	${ROOT}/src/port/profiles.c
	${ROOT}/src/port/videomode.c
	${ROOT}/src/update/update_stub.c)

# zlib, for the screen captures' PNG files (src/port/zlib.mk)
set(ZLIB_SOURCES)
foreach(f adler32 compress crc32 deflate inffast inflate inftrees trees uncompr zutil)
	list(APPEND ZLIB_SOURCES ${ROOT}/third_party/zlib/${f}.c)
endforeach()

set(APP_SOURCES host_sdl.c)
if(APPLE)
	set(MAC_ICON ${CMAKE_CURRENT_SOURCE_DIR}/icon/bmapple3.icns)
	set_source_files_properties(${MAC_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
	list(APPEND APP_SOURCES ${MAC_ICON})
endif()
if(WIN32)
	enable_language(RC)
	list(APPEND APP_SOURCES bmapple3.rc)
endif()

add_executable(bmapple3 WIN32 MACOSX_BUNDLE
	${APP_SOURCES} ${PORT_SOURCES} ${CORE_SOURCES} ${ZLIB_SOURCES})

target_compile_definitions(bmapple3 PRIVATE BMAPPLE3_HOST_LIBC BMAPPLE3_DESKTOP
	BMAPPLE3_VERSION="${BMAPPLE3_VERSION}")
target_include_directories(bmapple3 PRIVATE
	${ROOT}/src/port ${ROOT}/src/apple3 ${ROOT}/src/apple3/shim
	${ROOT}/third_party/gssquared/src ${ROOT}/third_party/z80 ${ROOT}/third_party/zlib)
target_link_libraries(bmapple3 PRIVATE SDL3::SDL3 miniz)
if(WIN32)
	target_link_libraries(bmapple3 PRIVATE ws2_32)
	# POSIX bits the port uses that MinGW lacks (mkdir's mode, fsync)
	target_compile_options(bmapple3 PRIVATE
		$<$<COMPILE_LANGUAGE:C,CXX>:-include ${CMAKE_CURRENT_SOURCE_DIR}/compat.h>)
	# one .exe: no MinGW DLLs beside it
	target_link_options(bmapple3 PRIVATE -static -static-libgcc -static-libstdc++)
endif()

# The Z80 core and zlib are someone else's: no warnings from them
set_source_files_properties(${ROOT}/third_party/z80/z80.c ${ZLIB_SOURCES} PROPERTIES COMPILE_OPTIONS "-w")

set_target_properties(bmapple3 PROPERTIES
	OUTPUT_NAME BMApple3
	MACOSX_BUNDLE_BUNDLE_NAME BMApple3
	MACOSX_BUNDLE_GUI_IDENTIFIER com.github.jhonnaker1.bmapple3
	MACOSX_BUNDLE_ICON_FILE bmapple3.icns
	MACOSX_BUNDLE_BUNDLE_VERSION ${BMAPPLE3_VERSION}
	MACOSX_BUNDLE_SHORT_VERSION_STRING ${BMAPPLE3_VERSION})
