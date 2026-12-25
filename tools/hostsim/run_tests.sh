#!/bin/bash
#
# Runs the emulator port on the PC (see host_sim.c) through a set of
# scripted tests and checks the results.
#
#   tools/hostsim/run_tests.sh
#   BMAPPLE3_ROMS=~/mame0281-arm64/roms BMAPPLE3_IMAGES=~/apple3 tools/hostsim/run_tests.sh
#
# Apple's boot ROM can't be shipped: BMAPPLE3_ROMS is a folder with MAME's
# apple3.zip (or apple3.rom itself); ~/mame0281-arm64/roms by default. The
# disks: Apple's Business BASIC 1.23 and SOS 1.3 System Utilities (.dsk),
# and System Utilities 1.1 (.woz), are fetched from the Asimov archive's
# mirror into ~/.cache/bmapple3 (checked against their SHA-256). With
# BMAPPLE3_IMAGES set to a folder with bosboot.dsk and demodisk.dsk (BOS and
# the Apple /// Plus demonstrations), they are tried too; with
# Apple3Apple][emulation.dsk and dos33.dsk (Apple's Apple II emulation disk
# and an Apple II DOS 3.3 System Master), the Apple II graphics modes. Output, including
# screenshots (.ppm), goes to tools/hostsim/out/. BMAPPLE3_TEST_OPTS adds
# options to every test's command line (BMAPPLE3_TEST_OPTS=timing=documented
# runs them all with the hardware-documented CPU timing).
#

set -u

HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
OUT=$HERE/out
SIM=$HERE/build/bmapple3_sim
CACHE=${XDG_CACHE_HOME:-$HOME/.cache}/bmapple3

make -s -C "$HERE" -j"$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 2)" || exit 1

rm -rf "$OUT"
mkdir -p "$OUT" "$CACHE"

FAILED=0
pass() { echo "PASS  $1"; }
fail() { echo "FAIL  $1: $2"; FAILED=$((FAILED + 1)); }

# run NAME REFRESH CMDLINE SCRIPT [ROMS]: runs the simulator in out/NAME, a
# stand-in SD card with the ROM files of the folder ROMS (none by default)
# in its roms folder.
run() {
    local name=$1 refresh=$2 cmdline=$3 script=$4 roms=${5-}
    mkdir -p "$OUT/$name/roms"
    if [ -n "$roms" ] && [ ! -f "$OUT/$name/roms/.copied" ]; then
        cp "$roms"/* "$OUT/$name/roms/" 2>/dev/null
        touch "$OUT/$name/roms/.copied"
    fi
    (cd "$OUT/$name" && printf "$script" | BMAPPLE3_REFRESH=$refresh \
        BMAPPLE3_CMDLINE="root=. $cmdline ${BMAPPLE3_TEST_OPTS-}" "$SIM" > log.txt 2>&1)
}

# check_log NAME REGEX MESSAGE: the log must contain REGEX
check_log() {
    if grep -Eq "$2" "$OUT/$1/log.txt"; then
        pass "$1: $3"
    else
        fail "$1" "$3 (see out/$1/log.txt)"
    fi
}

# check_no_log NAME REGEX MESSAGE: the log must not contain REGEX
check_no_log() {
    if grep -Eq "$2" "$OUT/$1/log.txt"; then
        fail "$1" "$3 (see out/$1/log.txt)"
    else
        pass "$1: $3"
    fi
}

# check_cfg NAME FILE REGEX MESSAGE: out/NAME/FILE must have a line REGEX
check_cfg() {
    if grep -Eq "$3" "$OUT/$1/$2" 2>/dev/null; then
        pass "$1: $4"
    else
        fail "$1" "$4 (not in out/$1/$2)"
    fi
}

# check_text NAME REGEX MESSAGE: the Apple III's screen (the script's "text"
# command, in the log) must have a line REGEX
check_text() {
    if sed -n '/screen:$/,/end of screen/p' "$OUT/$1/log.txt" | grep -Eq "$2"; then
        pass "$1: $3"
    else
        fail "$1" "$3 (see the screen in out/$1/log.txt)"
    fi
}

no_underruns() {
    if grep -q "underruns [1-9]" "$OUT/$1/log.txt"; then
        fail "$1" "audio underrun (see out/$1/log.txt)"
    else
        pass "$1: no audio underruns"
    fi
}

# sound_made NAME: something other than silence reached the output
sound_made() {
    local changes
    changes=$(grep "changing samples" "$OUT/$1/log.txt" | tail -1 | sed 's/.*changing samples \([0-9]*\).*/\1/')
    if [ "${changes:-0}" -gt 0 ]; then
        pass "$1: sound output"
    else
        fail "$1" "no sound reached the output"
    fi
}

# count NAME FILE R G B: how many pixels of that colour (as the RGB565
# frame buffer has it) the screenshot has
count() {
    python3 - "$OUT/$1/$2.ppm" "$3" "$4" "$5" <<'EOF'
import sys
try:
    data = open(sys.argv[1], 'rb').read()
except OSError:
    print(0)
    sys.exit(0)
parts = data.split(b'\n', 3)
px = parts[3]
r, g, b = (int(v) for v in sys.argv[2:5])
want = bytes([(r >> 3) * 255 // 31, (g >> 2) * 255 // 63, (b >> 3) * 255 // 31])
print(sum(1 for i in range(0, len(px), 3) if px[i:i + 3] == want))
EOF
}

# The menu's green (osd.c).
GREEN="51 255 102"

# colour NAME FILE R G B MIN WHAT: at least MIN pixels of that colour
colour() {
    local n
    n=$(count "$1" "$2" $3 $4 $5)
    if [ "$n" -ge "$6" ]; then
        pass "$1: $7"
    else
        fail "$1" "$7 (only $n pixels in out/$1/$2.ppm)"
    fi
}

# ---- The ROM and the disks -----------------------------------------------

ROMS=${BMAPPLE3_ROMS:-$HOME/mame0281-arm64/roms}
ROM=$CACHE/apple3.rom
if [ -f "$ROMS/apple3.rom" ]; then
    cp "$ROMS/apple3.rom" "$ROM"
elif [ -f "$ROMS/apple3.zip" ]; then
    unzip -p "$ROMS/apple3.zip" apple3.rom > "$ROM" 2>/dev/null
fi
if [ ! -s "$ROM" ] || [ "$(wc -c < "$ROM" | tr -d ' ')" != 4096 ]; then
    # Apple's ROM can't be shipped (so not on CI): only what needs no ROM
    echo "No Apple III boot ROM (set BMAPPLE3_ROMS to a folder with MAME's"
    echo "apple3.zip for the full tests): the builds and the no-ROM test only."
    make -s -C "$ROOT/tools/a3run" build/units > "$OUT/units-build.txt" 2>&1 \
        && pass "units: tools/a3run builds" \
        || fail units "tools/a3run doesn't build (see out/units-build.txt)"
    mkdir -p "$OUT/norom"
    run norom 60 "" '300 shot norom.ppm\n301 quit\n'
    check_log norom "no boot ROM" "no ROM is reported"
    colour norom norom $GREEN 200 "the menu says so"
    exit $((FAILED > 0))
fi

ASIMOV=https://mirrors.apple2.org.za/ftp.apple.asimov.net/images/apple3
# fetch FILE URL SHA256: a test disk, into the cache
fetch() {
    local f=$CACHE/$1
    if [ ! -f "$f" ]; then
        curl -sfL -o "$f.part" "$2" && mv "$f.part" "$f"
    fi
    if [ -f "$f" ] && [ "$(shasum -a 256 "$f" | cut -d' ' -f1)" != "$3" ]; then
        echo "$1: not the disk expected (SHA-256); left out"
        rm -f "$f"
    fi
    [ -f "$f" ]
}
fetch busbasic123.dsk "$ASIMOV/programming/basic/Apple3BusBasic1.23.dsk" \
    182def3fe37515902e5e59338db5648a8727b49e525bf1db753941683fbff602 || exit 1
fetch sysutils13.dsk "$ASIMOV/system/Apple3SOS1.3SysUtils.dsk" \
    ca38eab537738cdc2b7b27328957134f945d1dd06cbb6474a0b37bee073c89b3 || exit 1
fetch sysutils11.woz "$ASIMOV/system/SOS%20System%20Utilities%20-%20System%20Utilties.woz" \
    a30b850f00b68f9db3a09e6d87cf0a6f1ce27347440a630358760fab4b3217e6 || exit 1

# Games and Apple's dealer diagnostics, from apple3.org (left out if they
# can't be fetched)
A3ORG=https://www.apple3.org/Software
GAMES=1
fetch apple3-chomp.dsk "$A3ORG/games/apple3-chomp.dsk" \
    4b52479d0f7cb302bc1ce1f8a9da2bcdbbde03f1a849b1031ed53cf76b674b8b || GAMES=0
fetch a3-sandman.dsk "$A3ORG/games/a3-sandman.dsk" \
    a836acb6b9dec5160a7a81c131208d92891a4c51f8495d12f14d77ff782caaee || GAMES=0
fetch tic-tac-toe.dsk "$A3ORG/games/tic-tac-toe.dsk" \
    96584e0bfd9084f053e24f721c8f410008bbdcd701e72902677082d861753220 || GAMES=0
fetch Apple3Diagnostics.dsk "$A3ORG/system/Apple3Diagnostics.dsk" \
    90d505e1e0572fcc885c4d0543d48d6c088b562b297665b3aa411c6644183a40 || GAMES=0
fetch Apple3Confidence.dsk "$A3ORG/system/Apple3Confidence.dsk" \
    9237844d083015e88c277cd7aea514256484b72ac57aff5e72dc34a29bd72cbf || GAMES=0

# card NAME DISK...: a stand-in SD card in out/NAME with the ROM and copies
# of the disks (from the cache, or a path)
card() {
    local name=$1 d
    shift
    mkdir -p "$OUT/$name/roms" "$OUT/$name/disks"
    cp "$ROM" "$OUT/$name/roms/"
    for d in "$@"; do
        if [ -f "$d" ]; then cp "$d" "$OUT/$name/disks/"; else cp "$CACHE/$d" "$OUT/$name/disks/"; fi
    done
}

# run NAME CMDLINE SCRIPT: runs the simulator on out/NAME's card, on a
# Circle core's 128K stack
run() {
    local name=$1 cmdline=$2 script=$3
    mkdir -p "$OUT/$name"
    (cd "$OUT/$name" && printf "$script" | BMAPPLE3_SIM_STACK_KB=128 BMAPPLE3_REFRESH=60 \
        BMAPPLE3_CMDLINE="root=. $cmdline ${BMAPPLE3_TEST_OPTS-}" "$SIM" > log.txt 2>&1)
}

# ---- Tests ------------------------------------------------------------------

# The card ROMs the unit tests use, from MAME's zips (each test is skipped
# without its ROM)
CARDROMS=$CACHE/cardroms
mkdir -p "$CARDROMS"
[ -f "$ROMS/a2mouse.zip" ] && unzip -oqj "$ROMS/a2mouse.zip" 341-0269.2b 341-0270-c.4b -d "$CARDROMS" 2>/dev/null
[ -f "$ROMS/cmsscsi.zip" ] && unzip -oqj "$ROMS/cmsscsi.zip" "cms scsi ii interface card rom 3-1-90.bin" -d "$CARDROMS" 2>/dev/null
[ -f "$ROMS/a2focdrv.zip" ] && unzip -oqj "$ROMS/a2focdrv.zip" focusrom.bin -d "$CARDROMS" 2>/dev/null
[ -f "$ROMS/softcard3.zip" ] && unzip -oqj "$ROMS/softcard3.zip" softcard3.rom -d "$CARDROMS" 2>/dev/null

# The core's chips on their own (tools/a3run/units.cpp): the clock chip's
# interrupts, the 6522's T2 counting lines, the Mockingboard, the Mouse
# Card's 68705, the CMS SCSI and Focus Drive firmware, the Grafex's uPD7220
# (against MAME's picture).
if make -s -C "$ROOT/tools/a3run" build/units > "$OUT/units-build.txt" 2>&1; then
    (cd "$OUT" && GRAFEX_PGM="$OUT/grafex.pgm" "$ROOT/tools/a3run/build/units" "$ROM" "$CARDROMS" > "$OUT/units.txt" 2>&1)
    rm -f "$OUT/units-hd.img"
    cat "$OUT/units.txt"
    FAILED=$((FAILED + $(grep -c '^FAIL' "$OUT/units.txt")))
else
    fail units "tools/a3run doesn't build (see out/units-build.txt)"
fi

# No ROM on the card: a message, no crash.
mkdir -p "$OUT/norom"
run norom "" '300 shot norom.ppm\n301 quit\n'
check_log norom "no boot ROM" "no ROM is reported"
colour norom norom $GREEN 200 "the menu says so"

# No disk: the boot ROM says RETRY (as on MAME).
card nodisk
run nodisk "" '300 text\n301 quit\n'
check_log nodisk "boot ROM ./roms/apple3.rom" "the boot ROM is read"
check_text nodisk "^RETRY" "RETRY with no disk"

# Business BASIC: SOS boots from .D1, BASIC lists its disk, takes a line.
card basic busbasic123.dsk
run basic "disk1=./disks/busbasic123.dsk" \
    '2400 text\n2410 type PRINT 6*7\\n\n2700 text\n2700 shot basic.ppm\n2701 audio\n2701 quit\n'
check_log basic "Apple III, 256K" "a 256K Apple III"
check_text basic "BLOCKS FREE: 1 +BLOCKS USED: 279" "SOS starts Business BASIC, which lists its disk"
check_text basic "^42$" "PRINT 6*7 is 42 (the keyboard)"
check_log basic "speed (9[89]|10[0-2])%" "it runs at the Apple III's speed"
no_underruns basic
sound_made basic

# 512K, an external drive and writing: SAVE a program on .D2, then start
# afresh with the changed image and run it.
card write busbasic123.dsk sysutils13.dsk
run write "ram=512 disk1=./disks/busbasic123.dsk disk2=./disks/sysutils13.dsk" \
    '2400 type 10 PRINT "HELLO FROM D2"\\nSAVE .D2/HI\\n\n2900 type CATALOG .D2\\n\n3300 text\n3500 quit\n'
check_log write "Apple III, 512K" "512K"
check_text write "BASIC +00001 HI " "the program is saved on .D2"
check_no_log write "writeback failed|can't be saved|not written" "and the image is saved without errors (once, not again each second)"
mkdir -p "$OUT/write2/roms" && cp "$ROM" "$OUT/write2/roms/"
run write2 "disk1=../write/disks/busbasic123.dsk disk2=../write/disks/sysutils13.dsk" \
    '2400 type RUN .D2/HI\\n\n2700 text\n2701 quit\n'
check_text write2 "^HELLO FROM D2" "and read back from the image after a restart"

# Saved states: one taken while SOS is loading from .D1 and one at
# BASIC's prompt with a program typed in, each loaded by a fresh start on
# a card with the same disk but none in the drive: the first carries on
# loading, the second has the program.
card state busbasic123.dsk
run state "disk1=./disks/busbasic123.dsk" \
    '1500 savestate 1\n2400 type 10 PRINT "SAVED STATE"\\n\n2600 savestate 3\n2700 type NEW\\n\n2800 quit\n'
check_log state "savestate 1: 0" "a state is saved while SOS loads"
check_log state "savestate 3: 0" "and one at BASIC's prompt"
card state3 busbasic123.dsk && cp -R "$OUT/state/states" "$OUT/state3/"
run state3 "" \
    '100 loadstate 3\n200 type RUN\\n\n400 text\n401 quit\n'
check_text state3 "^SAVED STATE$" "loading it brings back the program, which runs"
card state1 busbasic123.dsk && cp -R "$OUT/state/states" "$OUT/state1/"
run state1 "" '100 loadstate 1\n1100 text\n1101 quit\n'
check_text state1 "BLOCKS FREE: 1 +BLOCKS USED: 279" "and SOS, loaded from a state mid-boot, carries on (the disk put back)"
check_cfg state1 bmapple3.cfg "^disk1=.*busbasic123.dsk" "the state's disk is the setting after it"

# The menu (F12), and the drive's disk after it.
card menu busbasic123.dsk
run menu "disk1=./disks/busbasic123.dsk" '600 key 0x45 1\n601 key 0x45 0\n660 shot menu.ppm\n700 key 0x29 1\n701 key 0x29 0\n2400 text\n2401 quit\n'
colour menu menu $GREEN 500 "F12 opens the menu"
check_text menu "BLOCKS FREE: 1 " "and SOS carries on after it"

# Wi-Fi settings changed in the menu keep the Wi-Fi key: Network (ten
# down), Wi-Fi Country (four down): GB. wifi NAME PSK MESSAGE
wifi() {
    local s="" f n
    tap() { s+="$1 key $2 1\n$(($1 + 1)) key $2 0\n"; }
    mkdir -p "$OUT/$1/roms" && cp "$ROM" "$OUT/$1/roms/"
    printf 'country=US\n\nnetwork={\n\tssid="Home"\n\tpsk=%s\n\tkey_mgmt=WPA-PSK\n}\n' "$2" > "$OUT/$1/wpa_supplicant.conf"
    tap 100 0x45
    f=110; for n in 1 2 3 4 5 6 7 8 9 10; do tap $f 0x51; f=$((f + 5)); done
    tap 162 0x28
    f=170; for n in 1 2 3 4; do tap $f 0x51; f=$((f + 5)); done
    tap 195 0x28; tap 200 0x2a; tap 205 0x2a
    run "$1" "" "${s}210 type GB\n230 key 0x28 1\n231 key 0x28 0\n260 quit\n"
    check_cfg "$1" wpa_supplicant.conf "^country=GB" "Wi-Fi: the country changed in the menu"
    if grep -qF "psk=$2" "$OUT/$1/wpa_supplicant.conf"; then
        pass "$1: $3"
    else
        fail "$1" "the Wi-Fi key was spoiled (see out/$1/wpa_supplicant.conf)"
    fi
}
# As wpa_passphrase writes it, not in quotes.
wifi wifikey 0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef "a key of 64 hex digits kept"
wifi wifiquote '"pass"word1"' "a password with a quote in it kept"

# ---- Menus, captures, the web UI's disks, profiles, the video mode, the clock

F12=0x45 ENTER=0x28 ESC=0x29 DOWN=0x51 UP=0x52
# key USAGE FRAME: a key pressed for two frames
key() { printf '%d key %s 1\\n%d key %s 0\\n' "$2" "$1" $(($2 + 2)) "$1"; }
# downs N FRAME: N presses of Down from FRAME, four frames apart
downs() {
    local i
    for ((i = 0; i < $1; i++)); do key $DOWN $(($2 + i * 4)); done
}
same() {
    if [ -f "$OUT/$1/$2.ppm" ] && cmp -s "$OUT/$1/$2.ppm" "$OUT/$1/$3.ppm"; then
        pass "$1: $2 and $3 are the same"
    else
        fail "$1" "$2 and $3 differ"
    fi
}
differ() {
    if [ -f "$OUT/$1/$2.ppm" ] && [ -f "$OUT/$1/$3.ppm" ] && ! cmp -s "$OUT/$1/$2.ppm" "$OUT/$1/$3.ppm"; then
        pass "$1: $2 and $3 differ"
    else
        fail "$1" "$2 and $3 should differ"
    fi
}
# not_in_file NAME FILE REGEX MESSAGE: the opposite of check_cfg
not_in_file() {
    if grep -Eq "$3" "$OUT/$1/$2" 2>/dev/null; then
        fail "$1" "$4 (it is in out/$1/$2)"
    else
        pass "$1: $4"
    fi
}
check_nolog() { check_no_log "$@"; }
# job FRAME JOB...: a web UI request, and its answer ten frames later
job() { printf '%d job %s\\n%d job-result\\n' "$1" "$2" $(($1 + 10)); }

# Screen captures: Shift+F12, and the web UI's button.
# is_capture NAME CAPTURE SHOT...: the PNG in screencaptures/ is the picture of
# one of the screenshots (which have 5, 6 and 5 bits of each colour)
is_capture() {
    local name=$1 capture=$2 shot shots=()
    shift 2
    for shot in "$@"; do shots+=("$OUT/$name/$shot.ppm"); done
    set -- "$name" "$capture"
    if python3 - "$OUT/$1/screencaptures/$2.png" "${shots[@]}" <<'PY'
import struct, sys, zlib
def png(path):
    d = open(path, 'rb').read()
    assert d[:8] == b'\x89PNG\r\n\x1a\n'
    at, chunks = 8, {}
    while at < len(d):
        n, kind = struct.unpack('>I4s', d[at:at + 8])
        body = d[at + 8:at + 8 + n]
        assert struct.unpack('>I', d[at + 8 + n:at + 12 + n])[0] == zlib.crc32(kind + body)
        chunks[kind] = body
        at += 12 + n
    assert kind == b'IEND'
    w, h, bits, mode = struct.unpack('>IIBB', chunks[b'IHDR'][:10])
    raw, size = zlib.decompress(chunks[b'IDAT']), {2: 3, 3: 1}[mode]
    assert bits == 8 and len(raw) == h * (w * size + 1)
    out = b''
    for y in range(h):
        line = raw[y * (w * size + 1):(y + 1) * (w * size + 1)]
        assert line[0] == 0
        out += line[1:]
    if mode == 3:
        pal = chunks[b'PLTE']
        out = b''.join(pal[i * 3:i * 3 + 3] for i in out)
    return w, h, out
w, h, picture = png(sys.argv[1])
masks = (0xf8, 0xfc, 0xf8)
def is_shot(path):
    _, size, _, frame = open(path, 'rb').read().split(b'\n', 3)
    top = w * (h * 9 // 10) * 3  # without the last lines, where messages are
    return size == b'%d %d' % (w, h) and len(frame) == len(picture) and all(
        (a ^ b) & masks[i % 3] == 0
        for i, (a, b) in enumerate(zip(picture[:top], frame[:top])))
assert any(is_shot(path) for path in sys.argv[2:])
PY
    then
        pass "$1: $2.png is the Apple III's picture"
    else
        fail "$1" "$2.png isn't the Apple III's picture"
    fi
}

card capture
mkdir -p "$OUT/capture/screencaptures"
echo other > "$OUT/capture/screencaptures/000007-other.png"
run capture "disk_activity=0" "300 key 0xe1 1\n302 key $F12 1\n302 shot a.ppm\n303 shot b.ppm\n304 shot c.ppm\n304 key $F12 0\n306 key 0xe1 0\n400 capture\n400 capture-result\n400 capture\n420 capture-result\n$(key $F12 430)450 shot menu.ppm\n451 capture\n460 capture-result\n$(key $ESC 470)500 quit\n"
check_log capture "screencaptures/000008-apple3-256k\.png" "Shift+F12: numbered after the highest there"
check_log capture "capture result: pending" "the web UI waits for the file"
check_log capture "capture: busy" "one web UI request at a time"
check_log capture "capture result: saved 000009-apple3-256k\.png" "the web UI gets the name"
check_log capture "capture result: failed" "none while the menu is open"
is_capture capture 000008-apple3-256k a b c
if [ "$(cat "$OUT/capture/screencaptures/000007-other.png")" = other ]; then
    pass "capture: files there are left alone"
else
    fail capture "a file there was overwritten"
fi
card capturefail
touch "$OUT/capturefail/screencaptures"
run capturefail "" '200 capture\n200 capture-result timeout\n210 capture\n230 capture-result\n240 quit\n'
check_log capturefail "capture result: timed out" "the web UI can give up"
check_log capturefail "capture result: failed" "and hears of a failure"

# Disks changed from the web UI as the Apple III runs.
card media busbasic123.dsk sysutils13.dsk
printf 'cassette' > "$OUT/media/disks/t.cas"
printf 'not a disk' > "$OUT/media/disks/bad.dsk"
# The same file in capitals, as FAT has it; Linux needs one of that name.
[ -e "$OUT/media/disks/BUSBASIC123.DSK" ] || cp "$OUT/media/disks/busbasic123.dsk" "$OUT/media/disks/BUSBASIC123.DSK"
run media "disk1=./disks/busbasic123.dsk" "$(job 100 'insert d2 | ./disks/BUSBASIC123.DSK')$(job 120 'insert d2 | ./disks/t.cas')$(job 140 'insert d2 | ./disks/none.dsk')$(job 160 'insert d9 | ./disks/sysutils13.dsk')$(job 180 'eject d3')$(job 2400 'insert d2 | ./disks/sysutils13.dsk')2420 type CATALOG .D2\\\\n\n2800 text\n$(job 2810 'insert d2 | ./disks/bad.dsk')$(job 2830 media)$(key $F12 2850)$(job 2870 media)$(job 2890 'eject d2')$(job 2910 media)2930 quit\n"
check_log media "job result: 409 It is already in Drive \.D1" "not one image in two drives"
check_log media "job result: 409 Not a floppy disk image" "nor a file that isn't a disk"
check_log media "job result: 409 The file can't be read" "nor one that isn't there"
check_log media "job result: 409 There is nothing in it" "an empty drive has nothing to eject"
check_text media "SOS.KERNEL" "a disk put in .D2 as BASIC runs is there to CATALOG"
check_log media "job result: 409 The image can't be used" "a damaged image is refused"
check_log media '"id":"d1","name":"Drive \.D1","kind":"floppy","inserted":true,"image":"[^"]*busbasic123\.dsk"\},\{"id":"d2","name":"Drive \.D2","kind":"floppy","inserted":true,"image":"[^"]*sysutils13\.dsk"' "and the disk that was there stays in"
check_log media '"id":"d2","name":"Drive \.D2","kind":"floppy","inserted":false' "a disk ejected (the menu closes for it)"
check_cfg media bmapple3.cfg "^disk2=$" "which is saved"
# Without the boot ROM the web UI is answered, not left waiting.
mkdir -p "$OUT/norommedia"
run norommedia "" "$(job 300 'insert d1 | ./disks/a.dsk')320 webui coldstart\n400 shot after.ppm\n401 quit\n"
check_log norommedia "job result: 409 The Apple III has no boot ROM yet" "no disks without the boot ROM"
colour norommedia after $GREEN 200 "and its message is still there"

# Profiles: made, renamed, switched to and deleted by the web UI.
card profile busbasic123.dsk sysutils13.dsk
printf 'palette=1\nvolume=80\nram=512\nslot2=mockingboard\ndisk1=./disks/busbasic123.dsk\n' > "$OUT/profile/bmapple3.cfg"
run profile "" "$(job 100 'create Work 3.1!')$(job 120 profiles)$(job 140 'delete work-3-1')$(job 160 'rename work-3-1 | My "III"')$(job 180 'rename main | Other')$(job 185 media)$(job 200 'switch work-3-1')$(job 220 'switch nothere')$(job 240 profiles)$(job 260 'insert d2 | ./disks/sysutils13.dsk')$(job 280 'switch main')400 quit\n"
check_log profile '"running":"work-3-1".*"id":"main","name":"Main","machine":"Apple III, 512K","tags":\["Mockingboard"\],"disks":\[\{"drive":"\.D1","image":"busbasic123\.dsk"\}\].*"name":"Work 3\.1!"' "a new profile runs, and is listed with Main"
check_log profile '"name":"My \\"III\\""' "renamed"
check_log profile "job result: 409 The running profile can't be deleted" "the running one can't be deleted"
check_log profile "job result: 409 Main keeps its name" "nor Main renamed"
check_log profile "job result: 409 There is no such profile" "one that isn't there"
check_log profile "is already running" "nor the running one switched to"
check_log profile "job result: 202" "a switch is answered"
check_log profile "reboot requested" "and reboots"
check_cfg profile bmapple3.cfg "^volume=80" "the shared settings stay where they were"
not_in_file profile bmapple3.cfg "^disk2=.*sysutils" "Main keeps its own disks"
check_cfg profile profiles/active.txt "^profile=main$" "the one to start with"
check_cfg profile profiles/work-3-1/bmapple3.cfg "^disk1=.*busbasic123\.dsk" "it starts as a copy of the running one"
check_cfg profile profiles/work-3-1/bmapple3.cfg "^disk2=.*sysutils13\.dsk" "and keeps what changes"
check_cfg profile profiles/work-3-1/bmapple3.cfg "^palette=1" "with the settings a profile has of its own"
not_in_file profile profiles/work-3-1/bmapple3.cfg "volume" "without the shared ones"
# The next boots: the other profile, then one that can't be read.
echo "profile=work-3-1" > "$OUT/profile/profiles/active.txt"
printf 'ram=128\ndisk2=./disks/sysutils13.dsk\n' > "$OUT/profile/profiles/work-3-1/bmapple3.cfg"
run profile "" "$(job 100 'delete work-3-1')$(job 120 media)150 quit\n"
check_log profile 'BMApple3: profile My "III"' "it starts at the next boot"
check_log profile "Apple III, 128K" "with its own memory"
check_no_log profile "Mockingboard card" "and cards"
check_log profile '"id":"d1"[^}]*"inserted":false' "not Main's disks"
check_log profile '"id":"d2"[^}]*"inserted":true,"image":"[^"]*sysutils13\.dsk"' "but its own"
echo "profile=gone" > "$OUT/profile/profiles/active.txt"
run profile "" "$(job 100 profiles)$(job 120 'delete work-3-1')$(job 140 profiles)160 quit\n"
check_log profile "Profile gone can't be read: started Main" "one that can't be read: Main"
check_log profile "Apple III, 512K" "with Main's settings"
check_log profile '"running":"main","message":"Profile gone' "and the web UI says so"
if [ -e "$OUT/profile/profiles/work-3-1" ]; then
    fail profile "the deleted profile is still there"
else
    pass "profile: one deleted, with its folder"
fi
# Menu, Profiles (six down), New (one down), a name.
card profilemenu
run profilemenu "" "$(key $F12 100)$(downs 6 110)145 shot main.ppm\n$(key $ENTER 150)$(key $DOWN 160)165 shot menu.ppm\n$(key $ENTER 170)180 type Mine\n$(key $ENTER 210)225 shot made.ppm\n240 quit\n"
check_cfg profilemenu profiles/mine/profile.txt "^name=Mine$" "New Profile in the menu"
check_log profilemenu "BMApple3: new profile Mine" "the Apple III runs as it"

# The video mode: menu, Video (eight down), Mode (one down).
modemenu() { printf '%s' "$(key $F12 100)$(downs 8 110)$(key $ENTER 155)$(downs 1 162)$(key $ENTER 170)"; }
vcard() { card "$1"; cp "$ROOT/sdcard/config.txt" "$ROOT/sdcard/video.txt" "$OUT/$1/"; }
vcard mode
BMAPPLE3_DISPLAY=config run mode "" "$(modemenu)$(downs 1 180)188 shot list.ppm\n$(key $ENTER 190)200 shot ask.ppm\n$(key $ENTER 210)300 quit\n"
check_cfg mode video.txt "^hdmi_mode=16$" "1080p in video.txt"
check_cfg mode video.txt "^hdmi_mode:1=16$" "for the Pi 4's second port too"
check_cfg mode video.txt "^sdtv_mode=0$" "composite left at NTSC"
if cmp -s "$ROOT/sdcard/config.txt" "$OUT/mode/config.txt"; then
    pass "mode: config.txt is left alone"
else
    fail mode "config.txt changed"
fi
vcard composite
BMAPPLE3_DISPLAY=composite run composite "" "$(modemenu)$(downs 3 180)$(key $ENTER 200)$(key $ESC 220)250 quit\n"
check_cfg composite video.txt "^sdtv_mode=2$" "composite PAL"
check_cfg composite video.txt "^enable_tvout=1$" "switched on for the Pi 4 B"
check_cfg composite video.txt "^hdmi_mode=4$" "HDMI left at 720p"
# From composite back to 720p: the card's own video.txt again.
vcard mode720
echo "hdmi_mode=99" > "$OUT/mode720/video.txt"
BMAPPLE3_DISPLAY=composite BMAPPLE3_DISPLAY_SIZE=720x480 run mode720 "" "$(modemenu)$(key $UP 180)$(key $UP 184)$(key $ENTER 200)$(key $ESC 220)250 quit\n"
if cmp -s "$ROOT/sdcard/video.txt" "$OUT/mode720/video.txt"; then
    pass "mode720: 720p is what the card comes with"
else
    fail mode720 "the menu's 720p isn't sdcard/video.txt"
fi
# A config.txt from before video.txt.
card oldconfig
git -C "$ROOT" show v0.1.0:sdcard/config.txt > "$OUT/oldconfig/config.txt" 2>/dev/null ||
    printf 'disable_overscan=1\nhdmi_group=1\nhdmi_mode=4\n[pi4]\nhdmi_group:1=1\nhdmi_mode:1=4\n[all]\n#hdmi_safe=1\nsdtv_mode=0\ngpu_mem=128\n' > "$OUT/oldconfig/config.txt"
echo "# mine" >> "$OUT/oldconfig/config.txt"
cp "$OUT/oldconfig/config.txt" "$OUT/oldconfig-before.txt"
BMAPPLE3_DISPLAY=config run oldconfig "" "$(modemenu)$(key $UP 180)$(key $ENTER 184)$(downs 1 190)$(key $ENTER 200)$(key $ESC 220)250 quit\n"
check_cfg oldconfig config.txt "^include video\.txt" "an older config.txt includes video.txt"
not_in_file oldconfig config.txt "^(hdmi_mode|hdmi_group|sdtv_mode)" "and no longer sets the mode"
check_cfg oldconfig config.txt "^# mine$" "the rest of it is kept"
check_cfg oldconfig video.txt "^hdmi_mode=16$" "the mode is in video.txt"
if cmp -s "$OUT/oldconfig-before.txt" "$OUT/oldconfig/config.txt.bak"; then
    pass "oldconfig: kept as config.txt.bak"
else
    fail oldconfig "config.txt.bak isn't the old config.txt"
fi

# The clock: menu, Network (ten down), Sync Time Now (eight down).
card clock
BMAPPLE3_IP=192.0.2.1 run clock "" "$(key $F12 100)$(downs 10 110)$(key $ENTER 165)$(downs 8 175)215 shot unset.ppm\n$(key $ENTER 220)250 shot syncing.ppm\n350 shot set.ppm\n$(key $ENTER 360)390 shot again.ppm\n490 shot done.ppm\n500 quit\n"
check_log clock "clock sync asked for" "Sync Time Now asks for the time"
differ clock unset syncing
differ clock syncing set
differ clock set again
same clock set done
check_nolog clock "reboot requested" "nothing else is chosen"
card clockoff
run clockoff "" "$(key $F12 100)$(downs 10 110)$(key $ENTER 165)$(downs 8 175)$(key $ENTER 215)240 shot off.ppm\n250 quit\n"
check_nolog clockoff "clock sync asked for" "not without a network"

# The updater (tools/update/test/run_tests.py tests more of it).
# A card with version 0.0.1's files, one of them changed by the user, and a
# zip with version 99.0.0's.
mkdir -p "$OUT/update/disks" "$OUT/update/roms" "$OUT/update-new/disks" "$OUT/update-old"
echo "old kernel" > "$OUT/update/kernel_2712.img"
echo "old readme" > "$OUT/update/README.txt"
echo "disable_overscan=1" > "$OUT/update/config.txt"
: > "$OUT/update/disks/a.dsk"
cp "$ROM" "$OUT/update/roms/"
: > "$OUT/update-history.txt"
gen() { python3 "$ROOT/tools/update/gen_update_manifest.py" "$@" --history "$OUT/update-history.txt" > /dev/null; }
cp "$OUT/update"/*.img "$OUT/update"/*.txt "$OUT/update-old/"
gen release --stage "$OUT/update-old" --version v0.0.1 --update-history
echo "gpu_mem=64" >> "$OUT/update/config.txt"
echo "new kernel" > "$OUT/update-new/kernel_2712.img"
echo "new readme" > "$OUT/update-new/README.txt"
echo "disable_overscan=0" > "$OUT/update-new/config.txt"
echo "disks go here" > "$OUT/update-new/disks/README.txt"
gen package --stage "$OUT/update-new" --version v99.0.0 --out "$OUT/update/bmapple3-update.zip"
PGDN=0x4e
# Not now (one up from the last row): the Apple III starts, nothing changes.
run update "" "100 shot list.ppm\n110 job insert d1 | disks/a.dsk\n150 job-result\n152 job media\n156 job-result\n$(key $PGDN 160)170 shot end.ppm\n$(key $UP 175)$(key $ENTER 185)500 text\n501 quit\n"
check_log update "update: /bmapple3-update\.zip found" "a waiting update is found"
check_log update "view 640x480" "its screen"
check_log update "job result: 409" "no disks from the web UI on it"
check_log update "job result: 200" "but the list of drives"
check_log update "Apple III, 256K" "Not Now starts the Apple III"
if [ -e "$OUT/update/bmapple3-update.zip" ]; then
    pass "update: the zip stays for next time"
else
    fail update "the zip has gone after Not Now"
fi
check_cfg update kernel_2712.img "^old kernel" "Not Now changes nothing"
# Update now (another one up), and yes.
run update "" "$(key $PGDN 100)$(key $UP 110)$(key $UP 120)$(key $ENTER 130)150 shot sure.ppm\n$(key $ENTER 160)300 shot done.ppm\n$(key $ENTER 310)700 quit\n"
check_log update "[Rr]eboot" "then it reboots"
check_cfg update kernel_2712.img "^new kernel" "the new kernel"
check_cfg update README.txt "^new readme" "and files"
check_cfg update disks/README.txt "disks go here" "and a new one"
check_cfg update config.txt "^gpu_mem=64" "a changed file is kept"
check_cfg update backup/kernel/vdev/kernel_2712.img "^old kernel" "the old kernel is backed up"
if [ -e "$OUT/update/bmapple3-update.zip" ] || [ -e "$OUT/update/update_tmp" ]; then
    fail update "the zip or update_tmp is still there"
else
    pass "update: the zip and its working files are gone"
fi

# WOZ images: System Utilities 1.1 from a .woz, 1.3 from a .dsk.
card woz sysutils11.woz sysutils13.dsk
run woz "disk1=./disks/sysutils11.woz" '3600 text\n3601 quit\n'
check_text woz "Apple /// Utilities +Main Menu +Version 1.1" "System Utilities start from a .woz"
mkdir -p "$OUT/woz13/roms" && cp "$ROM" "$OUT/woz13/roms/"
run woz13 "disk1=../woz/disks/sysutils13.dsk" '3600 text\n3601 quit\n'
check_text woz13 "Apple /// Utilities +Main Menu +Version 1.2" "and from a .dsk"

# The user's disks, if there are any: BOS and the system demonstrations.
IMAGES=${BMAPPLE3_IMAGES:-}
if [ -n "$IMAGES" ] && [ -f "$IMAGES/bosboot.dsk" ]; then
    card bos "$IMAGES/bosboot.dsk"
    run bos "disk1=./disks/bosboot.dsk" '1500 text\n1500 shot bos.ppm\n3600 text\n3601 quit\n'
    check_text bos "BOS 1.0 +03-DEC-93" "BOS's title (40 columns)"
    check_text bos "Apple /// BOS Program Switcher" "BOS's menu (80 columns)"
fi
if [ -n "$IMAGES" ] && [ -f "$IMAGES/demodisk.dsk" ]; then
    card demo "$IMAGES/demodisk.dsk"
    run demo "disk1=./disks/demodisk.dsk" '1500 text\n2500 text\n5000 shot demo.ppm\n5001 quit\n'
    check_text demo "Apple Business BASIC v1.1" "the demonstrations start Business BASIC"
    check_text demo "To see the menu, press ESCAPE" "and run"
    colour demo demo 0 119 34 30000 "colour graphics (the sales chart's green)"
fi
# Apple's Apple II emulation disk, then DOS 3.3: Applesoft's GR (lo-res
# with four text lines), full-screen lo-res and HGR with text (video mode
# ROM 342-0032's Apple II modes, chosen by VIA E PA6)
if [ -n "$IMAGES" ] && [ -f "$IMAGES/Apple3Apple][emulation.dsk" ] && [ -f "$IMAGES/dos33.dsk" ]; then
    card a2emu "$IMAGES/Apple3Apple][emulation.dsk" "$IMAGES/dos33.dsk"
    rm -f "$OUT/a2emu/bmapple3.cfg"   # "insert" saves disk1=
    BMAPPLE3_SIM_TYPE_FRAMES=3 run a2emu "disk1=./disks/Apple3Apple][emulation.dsk" \
        '700 key 0x28 1\n704 key 0x28 0\n1000 eject 1\n1010 insert 1 ./disks/dos33.dsk\n1100 key 0x28 1\n1104 key 0x28 0\n1700 text\n1800 type GR\\n\n1900 type FOR I=0 TO 15:COLOR=I:VLIN 0,39 AT I*2:VLIN 0,39 AT I*2+1:NEXT\\n\n2700 shot mixed.ppm\n2800 type POKE -16302,0\\n\n3000 shot full.ppm\n3100 type HGR:HCOLOR=3:HPLOT 0,0 TO 279,159:HPLOT 0,159 TO 279,0\\n\n3800 shot hgr.ppm\n3801 quit\n'
    rm -f "$OUT/a2emu/bmapple3.cfg"
    check_text a2emu "DOS VERSION 3.3" "Apple II emulation starts DOS 3.3"
    colour a2emu full 65 255 156 8000 "lo-res in the Apple II's colours (aqua, colour 14)"
    colour a2emu full 172 170 172 20000 "full-screen lo-res shows the text page as blocks"
    n=$(count a2emu mixed 172 170 172)
    if [ "$n" -ge 8000 ] && [ "$n" -lt 12000 ]; then
        pass "a2emu: GR's mixed mode: lo-res with four text lines"
    else
        fail a2emu "GR's mixed mode ($n grey pixels, see out/a2emu)"
    fi
    colour a2emu hgr 255 255 255 3000 "HGR with four text lines"
fi
# Games: Chomp and Tic-Tac-Toe are ProDOS-order .dsk images (the order is
# told by their contents); Sandman's demo waits on the 6522's timer 2.
if [ "$GAMES" = 1 ]; then
    card games apple3-chomp.dsk a3-sandman.dsk tic-tac-toe.dsk Apple3Diagnostics.dsk
    run games "disk1=./disks/apple3-chomp.dsk" '2400 text\n2401 quit\n'
    check_text games "D A N   A[.] K U N E S H|DAN A. KUNESH" "Chomp's title (a ProDOS-order .dsk)"
    mkdir -p "$OUT/tictactoe/roms" "$OUT/sandman/roms" "$OUT/diag/roms"
    cp "$ROM" "$OUT/tictactoe/roms/"; cp "$ROM" "$OUT/sandman/roms/"; cp "$ROM" "$OUT/diag/roms/"
    run tictactoe "disk1=../games/disks/tic-tac-toe.dsk" '2400 text\n2401 quit\n'
    check_text tictactoe "TIC TAC TOE" "Tic-Tac-Toe starts"
    run sandman "disk1=../games/disks/a3-sandman.dsk" '2400 shot title.ppm\n4200 shot demo.ppm\n4201 quit\n'
    if [ -f "$OUT/sandman/title.ppm" ] && [ -f "$OUT/sandman/demo.ppm" ] && \
       ! cmp -s "$OUT/sandman/title.ppm" "$OUT/sandman/demo.ppm"; then
        pass "sandman: the demo goes on from the title (the 6522's timer 2)"
    else
        fail sandman "the title stays (out/sandman)"
    fi
    # The joystick: a game starts on Space; the gamepad held up takes the
    # player (the orange figure beside the centre box) to the top of the
    # maze, as the Up arrow does; left alone, it stays beside the box
    mkdir -p "$OUT/sandjoy/roms" "$OUT/sandstill/roms"
    cp "$ROM" "$OUT/sandjoy/roms/"; cp "$ROM" "$OUT/sandstill/roms/"
    run sandjoy "disk1=../games/disks/a3-sandman.dsk" '3000 key 0x2c 1\n3004 key 0x2c 0\n3600 pad 0 0x1000\n4000 shot joy.ppm\n4001 quit\n'
    run sandstill "disk1=../games/disks/a3-sandman.dsk" '3000 key 0x2c 1\n3004 key 0x2c 0\n4000 shot still.ppm\n4001 quit\n'
    orange() {   # orange pixels in a box of the 560x192 screen: FILE X0 Y0 X1 Y1
        python3 -I -c '
import sys
f=sys.argv[1]; x0,y0,x1,y1=map(int,sys.argv[2:6])
p=open(f,"rb").read(); parts=p.split(b"\n",3); w=int(parts[1].split()[0]); d=parts[3]; n=0
for y in range(y0,y1):
    for x in range(x0,x1):
        i=((y*2)*w+x)*3
        if d[i]>200 and 60<d[i+1]<140 and d[i+2]<60: n+=1
print(n)' "$@" 2>/dev/null || echo 0
    }
    JT=$(orange "$OUT/sandjoy/joy.ppm" 150 0 230 20); JB=$(orange "$OUT/sandjoy/joy.ppm" 130 75 180 95)
    ST=$(orange "$OUT/sandstill/still.ppm" 150 0 230 20); SB=$(orange "$OUT/sandstill/still.ppm" 130 75 180 95)
    if [ "$JT" -gt 100 ] && [ "$JB" -lt 30 ] && [ "$ST" -lt 50 ] && [ "$SB" -gt 60 ]; then
        pass "sandjoy: the joystick moves Sandman's player"
    else
        fail sandjoy "the player didn't follow the joystick ($JT/$JB, still $ST/$SB; out/sandjoy, out/sandstill)"
    fi
    # the dealer diagnostics' ROM test (six Down arrows, Return)
    DIAG='2400 key 0x51 1\n2404 key 0x51 0\n2440 key 0x51 1\n2444 key 0x51 0\n2480 key 0x51 1\n2484 key 0x51 0\n2520 key 0x51 1\n2524 key 0x51 0\n2560 key 0x51 1\n2564 key 0x51 0\n2600 key 0x51 1\n2604 key 0x51 0\n2700 key 0x28 1\n2704 key 0x28 0\n4200 text\n4201 quit\n'
    run diag "disk1=../games/disks/Apple3Diagnostics.dsk" "$DIAG"
    check_text diag "^ROM +\\(PASSED\\)" "Apple's dealer diagnostics: ROM passed"
    # MAKE TEST DISKS writes a test format no .dsk can hold: it is saved as
    # Apple3Diagnostics.woz beside the .dsk (which stays as it was), and the
    # drive's setting follows it. Eight Down arrows, Return, 2, Return,
    # Return; keys one at a time (the program misses a fast Return).
    mkdir -p "$OUT/diskmake/roms" "$OUT/diskmake/disks"
    cp "$ROM" "$OUT/diskmake/roms/"; cp "$CACHE/Apple3Diagnostics.dsk" "$OUT/diskmake/disks/"
    K=''; f=2400; for i in 1 2 3 4 5 6 7 8; do K="$K$f key 0x51 1\n$((f+4)) key 0x51 0\n"; f=$((f+40)); done
    run diskmake "disk1=./disks/Apple3Diagnostics.dsk" \
        "${K}2900 key 0x28 1\n2904 key 0x28 0\n3600 key 0x1f 1\n3604 key 0x1f 0\n4200 key 0x28 1\n4204 key 0x28 0\n5400 key 0x28 1\n5404 key 0x28 0\n30000 text\n30001 quit\n"
    check_text diskmake "^DONE" "the diagnostics make a test disk"
    check_log diskmake "saved as ./disks/Apple3Diagnostics.woz" "which a .dsk can't hold: saved as a .woz beside it"
    if cmp -s "$OUT/diskmake/disks/Apple3Diagnostics.dsk" "$CACHE/Apple3Diagnostics.dsk"; then
        pass "diskmake: the .dsk stays as it was"
    else
        fail diskmake "the .dsk was changed"
    fi
    check_cfg diskmake bmapple3.cfg "^disk1=./disks/Apple3Diagnostics.woz" "and the drive's setting follows the .woz"
    # The DISK test: the dealer disk in .D1, the test disk in .D2, one
    # external drive: both read without errors, then the read/write test.
    K=''; f=2400; for i in 1 2 3 4; do K="$K$f key 0x51 1\n$((f+4)) key 0x51 0\n"; f=$((f+40)); done
    mkdir -p "$OUT/disktest/roms"; cp "$ROM" "$OUT/disktest/roms/"
    run disktest "disk1=../diskmake/disks/Apple3Diagnostics.dsk disk2=../diskmake/disks/Apple3Diagnostics.woz" \
        "${K}2700 key 0x28 1\n2704 key 0x28 0\n3600 key 0x28 1\n3604 key 0x28 0\n4800 key 0x1e 1\n4804 key 0x1e 0\n5400 key 0x28 1\n5404 key 0x28 0\n12000 text\n15600 key 0x28 1\n15604 key 0x28 0\n24000 text\n24001 quit\n"
    check_text disktest "TESTING EXTERNAL DRIVE 1" "the diagnostics' DISK test reads drive .D2"
    if [ "$(sed -n '/screen:$/,/end of screen/p' "$OUT/disktest/log.txt" | grep -c 'THERE WERE 0 \(ADDRESS\|DATA\) ERRORS')" -ge 4 ]; then
        pass "disktest: no address or data errors on either drive"
    else
        fail disktest "errors reading the disks (see out/disktest/log.txt)"
    fi
    check_text disktest "^DISK +\\(PASSED\\)" "and the DISK test passes (read/write too)"
    # Apple's Confidence program checks the machine as it starts (Return:
    # Machine Configuration).
    mkdir -p "$OUT/confidence/roms" "$OUT/confidence/disks"
    cp "$ROM" "$OUT/confidence/roms/"; cp "$CACHE/Apple3Confidence.dsk" "$OUT/confidence/disks/"
    run confidence "disk1=./disks/Apple3Confidence.dsk" '2400 key 0x28 1\n2404 key 0x28 0\n3600 text\n3601 quit\n'
    check_text confidence "Memory Map good for: 256K" "Apple's Confidence program finds 256K"
    check_text confidence "D\.6522( +\[\*\]){6}" "the D 6522 passes all six checks"
    check_text confidence "E\.6522( +\[\*\]){6}" "and the E 6522 too (its shift register clocked by CB1, the vertical blank, as on MAME)"
    check_text confidence "IRQ +\[\*\] +I/O NMI +\[\*\] +ACIA +\[\*\]" "and the IRQ, NMI and the 6551"
    # ...and with the hardware-documented CPU timing (timing=documented, NClock.hpp)
    mkdir -p "$OUT/doctiming/roms" "$OUT/doctiming/disks"
    cp "$ROM" "$OUT/doctiming/roms/"; cp "$CACHE/Apple3Confidence.dsk" "$OUT/doctiming/disks/"
    run doctiming "disk1=./disks/Apple3Confidence.dsk timing=documented" '2400 key 0x28 1\n2404 key 0x28 0\n3600 text\n3601 quit\n'
    check_log doctiming "hardware-documented CPU timing" "timing=documented is taken"
    check_text doctiming "Memory Map good for: 256K" "with it, Confidence finds 256K"
    check_text doctiming "D\.6522( +\[\*\]){6}" "and both 6522s pass"
    check_text doctiming "E\.6522( +\[\*\]){6}" "(the E 6522 too)"
    check_text doctiming "IRQ +\[\*\] +I/O NMI +\[\*\] +ACIA +\[\*\]" "and the IRQ, NMI and the 6551"
    # Its other tests, from the main menu (Escape, then down the list): the
    # memory test runs pass after pass...
    CONF='2400 key 0x28 1\n2404 key 0x28 0\n3600 key 0x29 1\n3604 key 0x29 0\n'
    down() { local f=$1 k=; shift; for i in $(seq "$1"); do k="$k$f key 0x51 1\n$((f+4)) key 0x51 0\n"; f=$((f+40)); done; printf '%s' "$k"; }
    ret() { printf '%s' "$1 key 0x28 1\n$(($1+4)) key 0x28 0\n"; }
    mkdir -p "$OUT/confmem/roms" "$OUT/confmem/disks"
    cp "$ROM" "$OUT/confmem/roms/"; cp "$CACHE/Apple3Confidence.dsk" "$OUT/confmem/disks/"
    run confmem "disk1=./disks/Apple3Confidence.dsk" "$CONF$(down 3800 1)$(ret 3900)6000 text\n6001 quit\n"
    check_text confmem "Memory Test +Pass: +2" "Confidence: the memory test passes (pass 2 by 100 s, as on MAME)"
    # ...the disk tests make a test diskette in .D2 and pass seek, read,
    # write and align on both drives...
    mkdir -p "$OUT/confdisk/roms" "$OUT/confdisk/disks"
    cp "$ROM" "$OUT/confdisk/roms/"; cp "$CACHE/Apple3Confidence.dsk" "$OUT/confdisk/disks/"
    dd if=/dev/zero of="$OUT/confdisk/disks/blank.dsk" bs=1024 count=140 2>/dev/null
    run confdisk "disk1=./disks/Apple3Confidence.dsk disk2=./disks/blank.dsk" \
        "$CONF$(down 3800 2)$(ret 3900)$(down 4200 2)$(ret 4300)$(ret 4600)4700 text\n5000 key 0x29 1\n5004 key 0x29 0\n5200 key 0x52 1\n5204 key 0x52 0\n5240 key 0x52 1\n5244 key 0x52 0\n$(ret 5300)9000 text\n9001 quit\n"
    check_text confdisk "CONFIGURATION COMPLETE" "Confidence: makes a test diskette in .D2"
    for t in Seek Read Write Align; do
        check_text confdisk "$t +\[\*\] +\[\*\] +\[ \]" "Confidence: $t passes on .D1 and .D2"
    done
    # ...the disk switch test sees the disk taken out and put back (MAME's
    # drive doesn't show the write-protect sensor change, so it waits)...
    mkdir -p "$OUT/confswitch/roms" "$OUT/confswitch/disks"
    cp "$ROM" "$OUT/confswitch/roms/"; cp "$CACHE/Apple3Confidence.dsk" "$OUT/confswitch/disks/"
    run confswitch "disk1=./disks/Apple3Confidence.dsk" \
        "$CONF$(down 3800 2)$(ret 3900)$(down 4200 1)$(ret 4300)5600 eject 1\n6200 insert 1 ./disks/Apple3Confidence.dsk\n6800 text\n6801 quit\n"
    check_text confswitch "Disk Switch +\[\*\]" "Confidence: the disk switch is detected on .D1"
    # ...and the ten video tests run to the end (their screens matched
    # MAME's pixel for pixel when this was written)
    mkdir -p "$OUT/confvideo/roms" "$OUT/confvideo/disks"
    cp "$ROM" "$OUT/confvideo/roms/"; cp "$CACHE/Apple3Confidence.dsk" "$OUT/confvideo/disks/"
    V=; f=4500; for i in $(seq 10); do V="$V$(ret $f)$(ret $((f+720)))"; f=$((f+1100)); done
    run confvideo "disk1=./disks/Apple3Confidence.dsk" "$CONF$(down 3800 3)$(ret 3900)${V}$f text\n$((f+1)) quit\n"
    check_text confvideo "End of Video Tests" "Confidence: the ten video tests run to the end"
else
    echo "(The games couldn't be fetched from apple3.org: their tests left out.)"
fi

# The serial port: Business BASIC prints to SOS's .PRINTER (the serial
# printer driver) into printer/serial.txt...
card printer busbasic123.dsk
run printer "serial=printer disk1=./disks/busbasic123.dsk" \
    '2400 type OPEN#1 AS OUTPUT,".PRINTER"\\n\n2600 type PRINT#1;"HELLO SERIAL PRINTER"\\n\n2800 type CLOSE\\n\n3200 quit\n'
if grep -q "HELLO SERIAL PRINTER" "$OUT/printer/printer/serial.txt" 2>/dev/null; then
    pass "printer: BASIC prints to printer/serial.txt through the 6551"
else
    fail printer "nothing printed in out/printer/printer/serial.txt"
fi
# ...and to a TCP server (serial=tcp:HOST:PORT), which records it
PORT=$((20000 + RANDOM % 20000))
python3 -I -c '
import socket, sys
s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
s.bind(("127.0.0.1", int(sys.argv[1]))); s.listen(1); s.settimeout(60)
c, _ = s.accept(); c.settimeout(20); data = b""
try:
    while b"HELLO" not in data or not data.endswith(b"\n"):
        d = c.recv(256)
        if not d: break
        data += d
except Exception: pass
open(sys.argv[2], "wb").write(data)
' "$PORT" "$OUT/tcp-received.txt" &
SERVER=$!
sleep 1
card tcp busbasic123.dsk
run tcp "serial=tcp:127.0.0.1:$PORT disk1=./disks/busbasic123.dsk" \
    '2400 type OPEN#1 AS OUTPUT,".PRINTER"\\n\n2600 type PRINT#1;"HELLO OVER TCP"\\n\n2800 type CLOSE\\n\n3200 quit\n'
wait $SERVER 2>/dev/null
check_log tcp "serial port connected to 127.0.0.1:$PORT" "serial=tcp: connects"
if grep -q "HELLO OVER TCP" "$OUT/tcp-received.txt" 2>/dev/null; then
    pass "tcp: the server gets what BASIC prints"
else
    fail tcp "the server got nothing (out/tcp-received.txt)"
fi

# ADTPro (opt-in: BMAPPLE3_ADTPRO=1, as its server opens a window; needs
# Java): its Apple III client, on a real-time simulator waiting on a port
# (serial=listen:), lists the server's folder, and receives a whole disk
# into .D2.
if [ -n "${BMAPPLE3_ADTPRO:-}" ] && command -v java > /dev/null; then
    ADT=$CACHE/ADTPro-2.1.0
    if [ ! -d "$ADT" ]; then
        curl -sfL -o "$CACHE/adtpro.tar.gz" \
            https://github.com/ADTPro/adtpro/releases/download/v_2_1_0/ADTPro-2.1.0.tar.gz \
            && [ "$(shasum -a 256 "$CACHE/adtpro.tar.gz" | cut -d' ' -f1)" = \
                 b5ece4d6aa19dd31a2bebdf7b11129ebac7b3402b1818f00e3571610d26c0b86 ] \
            && tar xzf "$CACHE/adtpro.tar.gz" -C "$CACHE" && rm -f "$CACHE/adtpro.tar.gz"
    fi
    # adtpro NAME CMDLINE SCRIPT: the simulator in out/NAME with ADTPro's
    # server (in the same folder) connected to it
    adtpro() {
        local name=$1 cmdline=$2 script=$3 port=$((20000 + RANDOM % 20000)) simpid javapid
        (cd "$OUT/$name" && printf "$script" | \
            BMAPPLE3_SIM_STACK_KB=128 BMAPPLE3_SIM_REALTIME=1 BMAPPLE3_REFRESH=60 \
            BMAPPLE3_CMDLINE="root=. serial=listen:$port $cmdline ${BMAPPLE3_TEST_OPTS-}" "$SIM" > log.txt 2>&1) &
        simpid=$!
        for i in $(seq 1 20); do grep -q 'listening on port' "$OUT/$name/log.txt" 2>/dev/null && break; sleep 0.5; done
        printf 'SerialIPPort=%s\nSerialIPHost=127.0.0.1\n' "$port" > "$OUT/$name/ADTPro.properties"
        (cd "$OUT/$name" && java -cp "$ADT/lib/ADTPro-2.1.0.jar:$ADT/lib/AppleCommander/AppleCommander-1.3.5.13-ac.jar:$ADT/lib/jssc/jssc-2.9.2.jar:$ADT/lib/jssc/slf4j-nop-1.7.9.jar" \
            org.adtpro.ADTPro localhost > adtpro.log 2>&1) &
        javapid=$!
        wait $simpid
        kill $javapid 2>/dev/null
        wait $javapid 2>/dev/null
        check_log "$name" "a connection to port $port" "ADTPro connects to serial=listen:"
    }
    if [ -f "$ADT/disks/ADTPROSOS-2.1.0.DSK" ]; then
        card adtpro "$ADT/disks/ADTPROSOS-2.1.0.DSK"
        adtpro adtpro "disk1=./disks/ADTPROSOS-2.1.0.DSK" '1800 type D\n1900 type \\n\n2700 text\n2701 quit\n'
        check_text adtpro "SELECT WITH RETURN, ESC CANCELS" "ADTPro's Apple III client lists the server's folder"
        # Business BASIC's disk from the server into a blank image in .D2
        # (R, its name, .D2 chosen with the down arrow): the image is then
        # the same disk, in ProDOS order (once the drive has stopped and
        # the last blocks are written to it)
        card adtrecv "$ADT/disks/ADTPROSOS-2.1.0.DSK"
        cp "$CACHE/busbasic123.dsk" "$OUT/adtrecv/BB.DSK"
        head -c 143360 /dev/zero > "$OUT/adtrecv/disks/blank.po"
        adtpro adtrecv "disk1=./disks/ADTPROSOS-2.1.0.DSK disk2=./disks/blank.po" \
            '1800 type R\n2000 type BB.DSK\\n\n2200 key 0x51 1\n2204 key 0x51 0\n2300 key 0x28 1\n2304 key 0x28 0\n6000 text\n6300 quit\n'
        check_text adtrecv "^COMPLETE!" "ADTPro's client receives a whole disk into .D2"
        if python3 -I - "$OUT/adtrecv/BB.DSK" "$OUT/adtrecv/disks/blank.po" <<'PYEOF'
import sys
src, dst = open(sys.argv[1], 'rb').read(), open(sys.argv[2], 'rb').read()
# the .dsk is in DOS order: ProDOS sector n of a track is DOS sector order[n]
order = [0, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 15]
po = b''.join(src[(t * 16 + order[n]) * 256:(t * 16 + order[n] + 1) * 256]
              for t in range(35) for n in range(16))
sys.exit(0 if po == dst else 1)
PYEOF
        then
            pass "adtrecv: and the image written is the disk sent, byte for byte"
        else
            fail adtrecv "out/adtrecv/disks/blank.po isn't the disk sent"
        fi
    else
        echo "(ADTPro couldn't be fetched: its test left out.)"
    fi
else
    echo "(Set BMAPPLE3_ADTPRO=1 to try ADTPro over the serial port too; it opens a window.)"
fi

# The ThunderClock Plus in slot 2 (its ROM from MAME's a2thunpl.zip): in
# its slot, and the Apple III still starts; without its ROM, said so.
TC_ROM="$CACHE/thunderclock plus rom.bin"
if [ -f "$ROMS/a2thunpl.zip" ]; then
    unzip -p "$ROMS/a2thunpl.zip" "thunderclock plus rom.bin" > "$TC_ROM" 2>/dev/null
fi
if [ -s "$TC_ROM" ]; then
    card clock busbasic123.dsk
    cp "$TC_ROM" "$OUT/clock/roms/"
    run clock "slot2=thclock disk1=./disks/busbasic123.dsk" '2400 text\n2401 quit\n'
    check_log clock "ThunderClock Plus card in slot 2" "the ThunderClock Plus is in slot 2"
    check_text clock "BLOCKS FREE: 1 " "and SOS starts with it"
    card noclockrom
    run noclockrom "slot2=thclock" '60 quit\n'
    check_log noclockrom "no roms/thunderclock plus rom.bin" "a card without its ROM is reported"
else
    echo "(The ThunderClock test needs MAME's a2thunpl.zip in BMAPPLE3_ROMS.)"
fi

# PCPI's Applicard (its Z80, ROM from MAME's a2aplcrd.zip) in slot 3: the
# user's cpmboot.po starts CP/M 2.2, and DIR lists the disk (as on MAME).
AC_ROM=$CACHE/applicard-v9.bin
[ -f "$ROMS/a2aplcrd.zip" ] && unzip -p "$ROMS/a2aplcrd.zip" applicard-v9.bin > "$AC_ROM" 2>/dev/null
if [ -n "$IMAGES" ] && [ -f "$IMAGES/cpmboot.po" ] && [ -s "$AC_ROM" ]; then
    card cpm "$IMAGES/cpmboot.po"
    cp "$AC_ROM" "$OUT/cpm/roms/"
    run cpm "slot3=applicard disk1=./disks/cpmboot.po" '3600 type DIR\\n\n4200 text\n4200 savestate 2\n4201 quit\n'
    check_log cpm "PCPI Applicard \\(CP/M\\) card in slot 3" "the Applicard is in slot 3"
    check_text cpm "^CP/M Ver 2.2" "CP/M 2.2 starts on its Z80"
    check_text cpm "^A: DUMP +COM : ASM +COM : PIP +COM" "and DIR lists the disk"
    # a state of it, loaded with no cards set: the Applicard is put in
    # and its Z80 carries on
    card cpmstate "$IMAGES/cpmboot.po"
    cp "$AC_ROM" "$OUT/cpmstate/roms/" && cp -R "$OUT/cpm/states" "$OUT/cpmstate/"
    run cpmstate "" '100 loadstate 2\n200 type STAT\\n\n600 text\n601 quit\n'
    check_log cpmstate "PCPI Applicard \\(CP/M\\) card in slot 3" "a CP/M state puts the Applicard in slot 3"
    check_text cpmstate "^A: R/W, Space: " "and CP/M carries on (STAT)"
else
    echo "(The Applicard test needs BMAPPLE3_IMAGES with cpmboot.po and MAME's a2aplcrd.zip.)"
fi

# The CFFA card and a hard disk: the user's apple3.hd (MAME's CHD, made a
# raw image with chdman, then as it is) with BOS on .D1, as their MAME
# setup has it.
CFFA_ROM=$CACHE/cffa20ee02.bin
if [ -f "$ROMS/cffa20ee02.bin" ]; then
    cp "$ROMS/cffa20ee02.bin" "$CFFA_ROM"
elif [ -f "$ROMS/a2cffa02.zip" ]; then
    unzip -p "$ROMS/a2cffa02.zip" cffa20ee02.bin > "$CFFA_ROM" 2>/dev/null
fi
CHDMAN=${BMAPPLE3_CHDMAN:-$(dirname "$ROMS")/chdman}
if [ -n "$IMAGES" ] && [ -f "$IMAGES/apple3.hd" ] && [ -f "$IMAGES/bosboot.dsk" ] \
   && [ -s "$CFFA_ROM" ] && [ -x "$CHDMAN" ]; then
    card hd "$IMAGES/bosboot.dsk"
    cp "$CFFA_ROM" "$OUT/hd/roms/"
    mkdir -p "$OUT/hd/harddisks"
    "$CHDMAN" extracthd -i "$IMAGES/apple3.hd" -o "$OUT/hd/harddisks/apple3.hdv" > /dev/null 2>&1
    # BOS lists the hard disk's programs; Business BASIC starts from it
    # (two Right arrows and Return), saves a program there...
    LAUNCH='2400 key 0x4f 1\n2404 key 0x4f 0\n2440 key 0x4f 1\n2444 key 0x4f 0\n2480 key 0x28 1\n2484 key 0x28 0\n'
    run hd "disk1=./disks/bosboot.dsk hd1=./harddisks/apple3.hdv" \
        "2300 text\n${LAUNCH}4200 text\n4210 type 10 PRINT \"HELLO FROM THE HARD DISK\"\\\\nSAVE HDTEST\\\\n\n4800 quit\n"
    check_log hd "CFFA 2.0 CompactFlash card in slot 1" "hd1= puts the CFFA card in slot 1"
    check_cfg hd bmapple3.cfg "^slot1=cffa2" "and keeps it there"
    check_text hd "Apple Writer ///" "BOS lists the hard disk's programs"
    check_text hd "Apple Business BASIC v1.23" "Business BASIC starts from the hard disk"
    # ...which is there after a restart
    mkdir -p "$OUT/hd2/roms" && cp "$ROM" "$CFFA_ROM" "$OUT/hd2/roms/"
    run hd2 "disk1=../hd/disks/bosboot.dsk hd1=../hd/harddisks/apple3.hdv" \
        "${LAUNCH}4200 type RUN HDTEST\\\\n\n4700 text\n4701 quit\n"
    check_text hd2 "^HELLO FROM THE HARD DISK" "a program saved on the hard disk runs after a restart"
    # MAME's CHD itself, read and written in place (it holds only the hunks
    # written so far: 5 MB of its 32), and chdman reads back what was written
    cp "$IMAGES/apple3.hd" "$OUT/hd/harddisks/mame.chd"
    mkdir -p "$OUT/hdchd/roms" && cp "$ROM" "$CFFA_ROM" "$OUT/hdchd/roms/"
    run hdchd "disk1=../hd/disks/bosboot.dsk hd1=../hd/harddisks/mame.chd" \
        "2300 text\n${LAUNCH}4200 text\n4210 type 10 PRINT \"HELLO FROM THE CHD\"\\\\nSAVE HDTEST\\\\n\n4800 quit\n"
    check_text hdchd "Apple Writer ///" "BOS lists the programs on MAME's CHD"
    mkdir -p "$OUT/hdchd2/roms" && cp "$ROM" "$CFFA_ROM" "$OUT/hdchd2/roms/"
    run hdchd2 "disk1=../hd/disks/bosboot.dsk hd1=../hd/harddisks/mame.chd" \
        "${LAUNCH}4200 type RUN HDTEST\\\\n\n4700 text\n4701 quit\n"
    check_text hdchd2 "^HELLO FROM THE CHD" "a program saved on the CHD runs after a restart"
    "$CHDMAN" extracthd -i "$OUT/hd/harddisks/mame.chd" -o "$OUT/hd/harddisks/back.hdv" > /dev/null 2>&1
    if grep -aq "HELLO FROM THE CHD" "$OUT/hd/harddisks/back.hdv" 2>/dev/null; then
        pass "hdchd: and chdman reads it from the CHD"
    else
        fail hdchd "chdman doesn't find the program in out/hd/harddisks/mame.chd"
    fi
    # a compressed CHD is refused, with what to do
    "$CHDMAN" copy -i "$IMAGES/apple3.hd" -o "$OUT/hd/harddisks/packed.chd" > /dev/null 2>&1
    mkdir -p "$OUT/hdpacked/roms" && cp "$ROM" "$CFFA_ROM" "$OUT/hdpacked/roms/"
    run hdpacked "disk1=../hd/disks/bosboot.dsk hd1=../hd/harddisks/packed.chd" '60 quit\n'
    check_log hdpacked "packed.chd is a compressed CHD: chdman" "a compressed CHD is refused, with what to do"
    rm -f "$OUT/hd/harddisks/"*   # 37 MB each
else
    echo "(The hard disk tests need BMAPPLE3_IMAGES with apple3.hd and bosboot.dsk, MAME's a2cffa02.zip and chdman.)"
fi

# More of MAME's cards: the Mockingboard, the Mouse Card and the Grafex-32
# with Business BASIC; SOS starts with them, F10 shows the Grafex's screen
# (its own size; black, as nothing has drawn) and back, and a state brings
# them back.
MOUSE_OK=0
[ -s "$CARDROMS/341-0270-c.4b" ] && [ -s "$CARDROMS/341-0269.2b" ] && MOUSE_OK=1
card cards busbasic123.dsk
CARDS="slot1=mockingboard slot3=grafex"
if [ $MOUSE_OK = 1 ]; then
    cp "$CARDROMS/341-0270-c.4b" "$CARDROMS/341-0269.2b" "$OUT/cards/roms/"
    CARDS="$CARDS slot2=mouse"
fi
run cards "$CARDS disk1=./disks/busbasic123.dsk" \
    '2400 text\n2400 shot apple.ppm\n2410 key 0x43 1\n2412 key 0x43 0\n2430 shot grafex.ppm\n2440 key 0x43 1\n2442 key 0x43 0\n2460 shot back.ppm\n2461 savestate 3\n2462 quit\n'
check_log cards "Mockingboard \\(sound\\) card in slot 1" "the Mockingboard is in slot 1"
check_log cards "Grafex-32 \\(graphics, F10\\) card in slot 3" "the Grafex-32 is in slot 3"
[ $MOUSE_OK = 1 ] && check_log cards "Apple II Mouse Card card in slot 2" "the Mouse Card is in slot 2"
check_text cards "BLOCKS FREE: 1 " "SOS starts Business BASIC with them"
if [ "$(head -c 15 "$OUT/cards/grafex.ppm" 2>/dev/null | sed -n 2p)" = "256 276" ] \
   && [ "$(head -c 15 "$OUT/cards/back.ppm" 2>/dev/null | sed -n 2p)" = "560 384" ]; then
    pass "cards: F10 shows the Grafex's screen, and the Apple III's again"
else
    fail cards "F10 doesn't switch to the Grafex's screen and back (out/cards/*.ppm)"
fi
card cardstate busbasic123.dsk
cp "$OUT/cards/roms/"* "$OUT/cardstate/roms/" && cp -R "$OUT/cards/states" "$OUT/cardstate/"
run cardstate "" '100 loadstate 3\n200 type PRINT 6*7\\n\n400 text\n401 quit\n'
check_log cardstate "Grafex-32 \\(graphics, F10\\) card in slot 3" "a state with them puts them back"
check_text cardstate "^42$" "and BASIC carries on"

# The Titan /// Plus II (from apple3.org): its startup disk shows the
# card's menu, as on MAME.
if fetch titan3plus2.dsk "$A3ORG/system/Titan%20III%20Plus%20IIe%20Startup%20Disk.dsk" \
    ef10790769a51df5f400f57d7bab9056f8703267865460e460988fe832017ea1; then
    card titan titan3plus2.dsk
    run titan "slot1=titan3plus2 disk1=./disks/titan3plus2.dsk" '1200 text\n1201 quit\n'
    check_log titan "Titan /// Plus II card in slot 1" "the Titan /// Plus II is in slot 1"
    check_text titan "TITAN +/// plus //e" "its startup disk shows the Titan's menu"
    check_text titan "3\\) +START APPLE //e EMULATION" "with //e emulation"
fi

# Microsoft's SoftCard /// (its ROM from MAME's softcard3.zip; the CP/M
# disk from apple3.org): CP/M 2.20 starts on its Z80 and DIR lists the disk,
# as on MAME.
if [ -s "$CARDROMS/softcard3.rom" ] && fetch softcard3-cpm.dsk "$A3ORG/system/os/APPLEIIICPM.DSK" \
    702fd952a551a301def87383e548dc17f863e5b5bb998f861ccaff24628733bf; then
    card softcard softcard3-cpm.dsk
    cp "$CARDROMS/softcard3.rom" "$OUT/softcard/roms/"
    run softcard "slot4=softcard3 disk1=./disks/softcard3-cpm.dsk" '600 text\n610 type DIR\\n\n700 text\n701 quit\n'
    check_text softcard "^Apple SoftCard /// CP/M" "CP/M starts on the SoftCard ///"
    check_text softcard "^A: DRIVER +SOS : ASM +COM" "and DIR lists the disk"
else
    echo "(The SoftCard /// test needs MAME's softcard3.zip in BMAPPLE3_ROMS.)"
fi

# Rob Justice's SOSHDBOOT ROM (soshdboot.bin, in MAME's apple3.zip) and his
# sos_selector_hd.po (github.com/robjustice/soshdboot, 16 MB): with ALPHA
# LOCK up (Caps Lock, then a cold start) SOS starts from the CFFA card's
# hard disk to the Selector /// menu, by frame 270 as on MAME; an empty
# second drive mustn't hold it up. Then the same ROM chosen in the menu
# (Machine, Boot ROM), which saves rom= and switches the Apple III off and
# on with it.
SOSHD_ROM=$CACHE/soshdboot.bin
[ -s "$SOSHD_ROM" ] || unzip -p "$ROMS/apple3.zip" soshdboot.bin > "$SOSHD_ROM" 2>/dev/null
if [ -s "$SOSHD_ROM" ] && [ -s "$CFFA_ROM" ] \
   && fetch sos_selector_hd.po "https://raw.githubusercontent.com/robjustice/soshdboot/154107c3dcf2e2084a60a1de1ade033d00fffb51/disks/sos_selector_hd.po" \
    42d664ca5813b49552daa465ede3ea05f8da390b374f3a6f152022995633ca9c; then
    for t in soshd soshdmenu; do
        card $t
        cp "$SOSHD_ROM" "$CFFA_ROM" "$OUT/$t/roms/"
        mkdir -p "$OUT/$t/harddisks"
        cp "$CACHE/sos_selector_hd.po" "$OUT/$t/harddisks/"
    done
    run soshd "rom=soshdboot.bin slot4=cffa2 hd1=./harddisks/sos_selector_hd.po" \
        '2 key 0x39 1\n4 key 0x39 0\n10 webui coldstart\n400 text\n401 quit\n'
    check_log soshd "boot ROM \./roms/soshdboot.bin" "rom=soshdboot.bin loads SOSHDBOOT"
    check_text soshd "^Selector " "SOS starts from the hard disk to Selector /// in 6 seconds"
    # F12, down 5 to Machine, Return, down 6 to Boot ROM, Return, down to
    # SOSHDBOOT, Return, F12
    K() { printf '%d key %s 1\\n%d key %s 0\\n' "$1" "$2" $(($1 + 2)) "$2"; }
    MENU=$(K 2 0x39; K 30 0x45; f=40; for i in 1 2 3 4 5; do K $f 0x51; f=$((f + 6)); done
           K 70 0x28; f=80; for i in 1 2 3 4 5 6; do K $f 0x51; f=$((f + 6)); done
           K 118 0x28; K 128 0x51; K 136 0x28; K 150 0x45)
    run soshdmenu "slot4=cffa2 hd1=./harddisks/sos_selector_hd.po" "${MENU}550 text\n551 quit\n"
    check_cfg soshdmenu bmapple3.cfg "^rom=soshdboot.bin" "the menu's Boot ROM choice is saved"
    check_text soshdmenu "^Selector " "and the Apple III starts again with it, from the hard disk"
    rm -f "$OUT"/soshd*/harddisks/*   # 16 MB each
else
    echo "(The SOSHDBOOT test needs MAME's apple3.zip and a2cffa02.zip, and Rob Justice's disk from GitHub.)"
fi

[ -z "$IMAGES" ] && echo "(Set BMAPPLE3_IMAGES to a folder with bosboot.dsk and demodisk.dsk to try them too.)"

echo
if [ $FAILED -eq 0 ]; then
    echo "All tests passed."
else
    echo "$FAILED test(s) failed."
fi
exit $((FAILED > 0))
