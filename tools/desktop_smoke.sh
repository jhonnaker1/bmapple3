#!/bin/bash
#
# Starts the desktop app (src/desktop) with no display, no sound and no
# ROM, and checks it is still running a few seconds later (at the
# No Boot ROM screen), for CI:
#
#   tools/desktop_smoke.sh build-desktop/BMApple3
#
set -u
APP=$1
CARD=$(mktemp -d)
LOG=$CARD/log.txt
BMAPPLE3_NO_ASK=1 SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy "$APP" root="$CARD" > "$LOG" 2>&1 &
PID=$!
sleep 8
if ! kill -0 $PID 2>/dev/null; then
    cat "$LOG"
    echo "FAIL: the app stopped"
    exit 1
fi
kill $PID
cat "$LOG"
for want in "the card is" "display refresh rate" "no boot ROM"; do
    grep -q "$want" "$LOG" || { echo "FAIL: no \"$want\" in the log"; exit 1; }
done
[ -d "$CARD/roms" ] || { echo "FAIL: no roms folder made"; exit 1; }
rm -rf "$CARD"
echo "PASS: the app starts"
