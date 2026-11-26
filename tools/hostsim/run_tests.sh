#!/bin/bash
#
# Runs the emulator port on the PC (see host_sim.c) through a set of
# scripted tests and checks the results.
#
#   tools/hostsim/run_tests.sh
#   BMTI994A_ROMS=~/mame/roms tools/hostsim/run_tests.sh
#
# Texas Instruments' ROMs can't be shipped, so the tests run a stand-in
# console ROM (make_test_rom.py): colour bars, and a red border and a tone
# while a key is down. With BMTI994A_ROMS set to a folder with the real
# ones (MAME's ti99_4a.zip, ti99_speech.zip and ti99_fdc.zip, or the files
# in them, or ti99sim's .ctg files), they also boot TI BASIC, type and run
# programs in it, and save one to a disk and load it back. Output,
# including screenshots (.ppm), goes to tools/hostsim/out/.
#

set -u

HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
OUT=$HERE/out
SIM=$HERE/build/bmti994a_sim

make -s -C "$HERE" -j"$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 2)" || exit 1

rm -rf "$OUT"
mkdir -p "$OUT/standin"
python3 "$HERE/make_test_rom.py" "$OUT/standin" || exit 1

FAILED=0
pass() { echo "PASS  $1"; }
fail() { echo "FAIL  $1: $2"; FAILED=$((FAILED + 1)); }

# run NAME REFRESH CMDLINE SCRIPT [ROMS]: runs the simulator in out/NAME, a
# stand-in SD card with the ROM files of the folder ROMS (the stand-in's)
# in its roms folder.
run() {
    local name=$1 refresh=$2 cmdline=$3 script=$4 roms=${5-$OUT/standin}
    mkdir -p "$OUT/$name/roms"
    if [ -n "$roms" ] && [ ! -f "$OUT/$name/roms/.copied" ]; then
        cp "$roms"/* "$OUT/$name/roms/" 2>/dev/null
        touch "$OUT/$name/roms/.copied"
    fi
    (cd "$OUT/$name" && printf "$script" | BMTI994A_REFRESH=$refresh \
        BMTI994A_CMDLINE="root=. $cmdline" "$SIM" > log.txt 2>&1)
}

# check_log NAME REGEX MESSAGE: the log must contain REGEX
check_log() {
    if grep -Eq "$2" "$OUT/$1/log.txt"; then
        pass "$1: $3"
    else
        fail "$1" "$3 (see out/$1/log.txt)"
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

no_underruns() {
    if grep -q "underruns [1-9]" "$OUT/$1/log.txt"; then
        fail "$1" "audio underrun (see out/$1/log.txt)"
    else
        pass "$1: no audio underruns"
    fi
}

# every_frame NAME: every display refresh showed a frame
every_frame() {
    local line frame presented
    line=$(grep "frames presented" "$OUT/$1/log.txt" | tail -1)
    frame=$(echo "$line" | sed 's/.*frame \([0-9]*\):.*/\1/')
    presented=$(echo "$line" | sed 's/.*: \([0-9]*\) frames presented/\1/')
    if [ -n "$frame" ] && [ "${presented:-0}" -ge "$frame" ]; then
        pass "$1: no dropped frames ($presented/$frame)"
    else
        fail "$1" "frames presented: $line"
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

# The TMS9918A's cyan and dark red (screen.c's default colours).
CYAN="66 235 245" DKRED="212 82 77"

# colour NAME FILE R G B MIN WHAT: at least MIN pixels of that colour
colour() {
    local n
    n=$(count "$1" "$2" $3 $4 $5)
    if [ "$n" -ge "$6" ]; then
        pass "$1: $7 ($2)"
    else
        fail "$1" "$7: only $n pixels in $2.ppm"
    fi
}

same() {
    if [ -f "$OUT/$1/$2.ppm" ] && [ -f "$OUT/$1/$3.ppm" ] && cmp -s "$OUT/$1/$2.ppm" "$OUT/$1/$3.ppm"; then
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

# USB HID usages used below.
F12=0x45 DOWN=0x51 ENTER=0x28 ESC=0x29 POWER=0x66 A=0x04 CAPS=0x39

# LINES FRAME LINE...: types each line (and Enter) from FRAME, 250 frames
# apart: TI BASIC misses keys typed while it takes in a line.
lines() {
    local f=$1
    shift
    for l in "$@"; do printf '%d type %s\\\\n\\n' "$f" "$l"; f=$((f + 250)); done
}
# KEY USAGE FRAME: press at FRAME, release two frames later
key() { printf '%d key %s 1\\n%d key %s 0\\n' "$2" "$1" $(($2 + 2)) "$1"; }
# HOLD USAGE FROM TO: held from FROM to TO
hold() { printf '%d key %s 1\\n%d key %s 0\\n' "$2" "$1" "$3" "$1"; }
# DOWNS N FRAME: N presses of Down from FRAME, four frames apart
downs() {
    local i
    for ((i = 0; i < $1; i++)); do key $DOWN $(($2 + i * 4)); done
}

echo "The stand-in console ROM, locked to a 60 Hz display"
run boot 60 "" "100 shot a.ppm\n101 shot b.ppm\n$(hold $A 110 140)130 shot key.ppm\n160 shot up.ppm\n300 audio\n301 quit\n"
check_log boot "made \./roms/TI-994A\.ctg" "TI-994A.ctg made from 994arom.bin and 994agrom.bin"
check_log boot "1 console ROM" "the console ROM found"
check_log boot "TI 59\.94 Hz, synchronised to the display" "an American TI locked to 60 Hz"
check_log boot "view 568x480" "the picture with its border, doubled"
colour boot a $CYAN 100000 "the TI's cyan backdrop"
same boot a b
colour boot key $DKRED 100000 "a key down: dark red (the TI read its keyboard)"
colour boot up $CYAN 100000 "and cyan again"
sound_made boot
no_underruns boot
every_frame boot

echo "A European TI (PAL)"
run pal 50 "pal=1" "100 shot a.ppm\n300 audio\n301 quit\n"
check_log pal "TI 50\.00 Hz, synchronised" "50 Hz, locked to a 50 Hz display"
colour pal a $CYAN 100000 "the picture"
run timer 50 "" "100 shot a.ppm\n300 audio\n301 quit\n"
check_log timer "timer paced" "an American TI on a 50 Hz display is timer paced"
no_underruns timer

echo "Sound at 44.1 and 48 kHz"
for rate in 44100 48000; do
    BMTI994A_SIM_RATE=$rate run sound$rate 60 "" "$(hold $A 100 400)$(hold $A 500 800)1000 audio\n1001 quit\n"
    line=$(grep "audio written" "$OUT/sound$rate/log.txt" | tail -1)
    max=$(echo "$line" | sed 's/.*after write max \([0-9]*\).*/\1/')
    cap=$(grep "sound open" "$OUT/sound$rate/log.txt" | head -1 | sed 's/.*, \([0-9]*\) frames.*/\1/')
    if [ -n "$max" ] && [ -n "$cap" ] && [ "$max" -le $((cap * 90 / 100)) ]; then
        pass "sound$rate: the sound buffer never fills ($max of $cap)"
    else
        fail sound$rate "the sound buffer filled: $line (capacity $cap)"
    fi
    no_underruns sound$rate
    sound_made sound$rate
done
run volume0 60 "volume=0" "$(hold $A 100 200)300 audio\n301 quit\n"
check_log volume0 "changing samples 0" "volume=0 is silent"

echo "Menu (F12)"
run menu 60 "" "100 shot before.ppm\n$(key $F12 110)130 shot menu.ppm\n$(key $ESC 140)160 shot after.ppm\n161 quit\n"
check_log menu "view 640x460" "F12 opens the menu"
differ menu before menu
same menu before after
run padmenu 60 "" '100 pad 0 0\n110 pad 0 0x0100\n114 pad 0 0\n130 quit\n'
check_log padmenu "view 640x460" "a gamepad's Home opens the menu"

echo "Settings are saved"
# Menu, Video (seven down), Show Disk Activity (five down): off.
run settings 60 "" "$(key $F12 100)$(downs 7 110)$(key $ENTER 150)$(downs 5 160)$(key $ENTER 190)$(key $F12 200)220 quit\n"
check_cfg settings bmti994a.cfg "^disk_activity=0" "Video > Show Disk Activity saved to bmti994a.cfg"
# Menu, Joysticks (six down), Joystick 1, two down from USB Gamepad 1.
run joysticks 60 "" "$(key $F12 100)$(downs 6 110)$(key $ENTER 140)$(key $ENTER 150)$(downs 2 160)$(key $ENTER 170)$(key $F12 180)200 quit\n"
check_cfg joysticks bmti994a.cfg "^joy1=gpio1" "Joystick 1 set to GPIO Joystick 1"
# Caps Lock is the TI's Alpha Lock, kept.
run alpha 60 "" "$(key $CAPS 100)120 quit\n"
check_cfg alpha bmti994a.cfg "^alpha_lock=0" "Caps Lock lifts Alpha Lock"

echo "Joysticks"
# The stand-in reads columns 0-5, not the joysticks': they mustn't show.
run joystick 60 "" "100 pad 0 0x1001\n130 shot a.ppm\n131 quit\n"
colour joystick a $CYAN 100000 "a joystick isn't a key"

echo "Save and load a state"
run states 60 "" "100 shot saved.ppm\n$(key $F12 110)$(downs 2 120)$(key $ENTER 135)$(key $ENTER 145)$(key $F12 200)$(downs 1 210)$(key $ENTER 230)$(key $ENTER 240)500 shot loaded.ppm\n501 quit\n"
check_log states "state saved" "saved"
check_log states "state loaded" "loaded"
[ -s "$OUT/states/snapshots/state1.img" ] && pass "states: snapshots/state1.img" || fail states "no snapshots/state1.img"
same states saved loaded

echo "Cartridges"
mkdir -p "$OUT/cart/cartridges"
python3 - "$OUT/cart/cartridges" <<'EOF'
import sys
# A cartridge's ROM (TESTC.BIN): the TI's header (>AA) and nothing else.
rom = bytearray(0x2000)
rom[0] = 0xAA
open(sys.argv[1] + '/TESTC.BIN', 'wb').write(rom)
EOF
run cart 60 "" "100 run ./cartridges/TESTC.BIN\n150 shot a.ppm\n151 quit\n"
check_log cart "made \./cartridges/TEST\.ctg" "TEST.ctg made from TESTC.BIN"
check_log cart "cartridge \./cartridges/TEST\.ctg" "the cartridge is in"
check_cfg cart bmti994a.cfg "^cartridge=\./cartridges/TEST\.ctg" "and kept in bmti994a.cfg"
colour cart a $CYAN 100000 "the TI started again"

echo "No console ROM"
mkdir -p "$OUT/norom/roms"
run norom 60 "" "100 shot a.ppm\n101 quit\n" ""
check_log norom "There is no TI-99/4A console ROM" "says so"
check_log norom "view 640x460" "on the screen"

echo "Web UI requests"
run reboot 60 "" '100 webui reboot\n160 quit\n'
check_log reboot "reboot requested" "reboots"
run coldstart 60 "" '100 webui coldstart\n160 quit\n'
check_log coldstart "Web UI: restart" "restarts the TI"

echo "The power key (Pi 400: Fn+F10) shuts down"
run powerkey 60 "" "$(key $POWER 100)160 quit\n"
check_log powerkey "Shutting down" "the power key while the TI runs"
check_log powerkey "power off requested" "the power key powers off"

echo "USB sticks"
# The sticks are usb/, usb2/ and usb3/ here; the card's top folder lists
# a folder for each stick plugged in ("USB:"), and a path in it is the
# stick's (src/port/fswrap.c, usbsticks.c).
mkdir -p "$OUT/usbsticks/usb"
: > "$OUT/usbsticks/usb/game.dsk"
BMTI994A_USB=1 run usbsticks 60 "" '100 ls .\n101 stat ./USB:\n102 stat ./USB:/game.dsk\n103 ls ./USB:/\n104 stat ./USB2:\n300 usb 1 0\n360 ls .\n361 stat ./USB:\n400 quit\n'
check_log usbsticks "ls \\.:.* USB:" "the card's top folder lists USB:"
check_log usbsticks "frame 101: stat \\./USB:: dir" "USB: is a folder"
check_log usbsticks "stat \\./USB:/game\\.dsk: file" "and /USB:/game.dsk the stick's file"
check_log usbsticks "ls \\./USB:/: game\\.dsk" "the stick's folder lists its files"
check_log usbsticks "stat \\./USB2:: missing" "no second stick, no USB2:"
check_log usbsticks "frame 361: stat \\./USB:: missing" "the stick pulled out: USB: is gone"
# The web UI starts a file on a stick by the stick's own path, "USB:/x.dsk";
# it goes in as the card's folder for it, /USB:/x.dsk.
BMTI994A_USB=1 run usbstart 60 "" '300 run USB:/game.dsk\n400 quit\n'
check_log usbstart "Web UI: starting /USB:/game\\.dsk" "the web UI starts a disk on a stick as /USB:/game.dsk"

echo "The shortest sound buffer (Pi 4 and 5)"
BMTI994A_SOUND_MIN_MS=40 run soundmin 60 "audio_buffer_ms=20" '100 quit\n'
check_log soundmin "sound buffer 20 ms is too short on this Pi; using 40 ms" "audio_buffer_ms=20 is raised to the board's 40 ms"

# ---- With Texas Instruments' ROMs ------------------------------------------

if [ -n "${BMTI994A_ROMS:-}" ]; then
    REAL=$OUT/realroms
    mkdir -p "$REAL"
    python3 - "$BMTI994A_ROMS" "$REAL" <<'EOF'
import os, shutil, sys, zipfile
src, dst = sys.argv[1], sys.argv[2]
for name in os.listdir(src):
    path = os.path.join(src, name)
    if name in ('ti99_4a.zip', 'ti99_speech.zip', 'ti99_fdc.zip'):
        with zipfile.ZipFile(path) as z:
            for member in z.namelist():
                if '/' not in member:
                    open(os.path.join(dst, member), 'wb').write(z.read(member))
    elif os.path.isfile(path) and not name.endswith('.zip'):
        shutil.copy(path, dst)
EOF
    echo "TI BASIC (the ROMs in $BMTI994A_ROMS)"
    # The title screen; any key, 1 for TI BASIC; a program that turns the
    # screen dark red (CALL SCREEN(7)) and plays a tone.
    run basic 60 "" "300 shot title.ppm\n$(key $A 310)$(key 0x1e 400)500 shot ready.ppm\n$(lines 520 '10 CALL SCREEN(7)' '20 CALL SOUND(1000,440,0)' '30 GOTO 30' RUN)1700 shot run.ppm\n1750 audio\n1751 quit\n" "$REAL"
    check_log basic "made \./roms/TI-994A\.ctg" "the console's TI-994A.ctg made"
    colour basic title $CYAN 50000 "the title screen"
    colour basic ready $CYAN 200000 "TI BASIC"
    colour basic run $DKRED 200000 "a typed program ran: CALL SCREEN(7)"
    sound_made basic
    no_underruns basic
    every_frame basic
    # A program typed, the state saved, NEW, the state loaded: the program
    # is back, and runs.
    run basicstate 60 "" "$(key $A 310)$(key 0x1e 400)$(lines 520 '10 CALL SCREEN(7)' '20 GOTO 20')$(key $F12 1100)$(downs 2 1110)$(key $ENTER 1125)$(key $ENTER 1135)$(lines 1300 NEW)$(key $F12 1600)$(downs 1 1610)$(key $ENTER 1625)$(key $ENTER 1635)1700 shot loaded.ppm\n$(lines 1750 RUN)2100 shot run.ppm\n2101 quit\n" "$REAL"
    check_log basicstate "state loaded" "a state saved in TI BASIC loads"
    colour basicstate loaded $CYAN 200000 "TI BASIC again"
    colour basicstate run $DKRED 200000 "the program typed before is back, and runs"
    if grep -q "speech ROM" "$OUT/basic/log.txt"; then
        check_log basic "Using speech ROM" "the Speech Synthesizer's ROM is good"
    fi
    if ls "$REAL" | grep -qi "fdc_dsr\|disk.bin\|ti-disk"; then
        echo "Disks (the Disk Controller)"
        mkdir -p "$OUT/disk/disks"
        python3 - "$OUT/disk/disks/blank.dsk" <<'EOF'
import sys
# A blank single sided, single density disk (V9T9: 360 sectors): its
# volume information block and an empty directory.
disk = bytearray(360 * 256)
vib = disk[0:256]
vib[0:10] = b'BLANK     '
vib[10:12] = (360).to_bytes(2, 'big')
vib[12] = 9
vib[13:16] = b'DSK'
vib[16] = 0x20
vib[17], vib[18], vib[19] = 40, 1, 1
vib[56] = 0x03
for i in range(56 + 45, 256):
    vib[i] = 0xFF
disk[0:256] = vib
open(sys.argv[1], 'wb').write(disk)
EOF
        cp "$OUT/disk/disks/blank.dsk" "$OUT/disk/blank-before.dsk"
        run disk 60 "dsk1=./disks/blank.dsk" "$(key $A 310)$(key 0x1e 400)$(lines 520 '10 CALL SCREEN(7)' '20 GOTO 20' 'SAVE DSK1.RED')1700 quit\n" "$REAL"
        check_log disk "disk controller" "the Disk Controller is there"
        if ! cmp -s "$OUT/disk/disks/blank.dsk" "$OUT/disk/blank-before.dsk" \
           && grep -aq "RED" "$OUT/disk/disks/blank.dsk"; then
            pass "disk: SAVE DSK1.RED written back to the card"
        else
            fail disk "the disk image wasn't written back"
        fi
        mkdir -p "$OUT/disk2/disks"
        cp "$OUT/disk/disks/blank.dsk" "$OUT/disk2/disks/"
        run disk2 60 "dsk1=./disks/blank.dsk" "$(key $A 310)$(key 0x1e 400)$(lines 520 'OLD DSK1.RED' RUN)1300 shot run.ppm\n1301 quit\n" "$REAL"
        colour disk2 run $DKRED 200000 "OLD DSK1.RED loads it back, and it runs"
        # A disk on a USB stick, in DSK1: pulling the stick out takes it out
        # of the drive, and bmti994a.cfg keeps it for the next boot.
        mkdir -p "$OUT/usbdisk/usb"
        cp "$OUT/disk/disks/blank.dsk" "$OUT/usbdisk/usb/game.dsk"
        BMTI994A_USB=1 run usbdisk 60 "dsk1=usb/game.dsk" '300 usb 1 0\n500 quit\n' "$REAL"
        check_log usbdisk "DSK1 usb/game\\.dsk" "a disk on the stick goes in DSK1"
        check_log usbdisk "USB stick USB: removed: 1 disk\\(s\\) taken out" "pulling the stick out takes it out"
    fi
else
    echo "(Set BMTI994A_ROMS to a folder with the TI's ROMs to test TI BASIC too.)"
fi

echo
if [ $FAILED -eq 0 ]; then
    echo "All tests passed."
else
    echo "$FAILED test(s) failed."
fi
exit $((FAILED > 0))
