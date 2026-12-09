#!/bin/bash
#
# Runs BMApple3 in the host simulator in real time, shown in a web page:
#
#   tools/hostsim/live.sh [ROMS_DIRECTORY] [PORT]
#
# then open http://127.0.0.1:PORT/ (default port 8064). The simulator's SD
# card is tools/hostsim/out/live, set up as the Pi's: the ROMs in its roms
# folder, from ROMS_DIRECTORY (apple3.rom and the cards' ROMs, or MAME's
# apple3.zip, a2cffa02.zip, a2thunpl.zip and a2aplcrd.zip, which are
# unzipped; ~/mame0281-arm64/roms by default), and the disks the tests
# fetched into ~/.cache/bmapple3 in its disks folder. Choosing Reboot (or
# Shut Down) in the menu starts it again. Ctrl+C stops it.
#
set -u

HERE=$(cd "$(dirname "$0")" && pwd)
ROMS_DIR=${1:-$HOME/mame0281-arm64/roms}
PORT=${2:-8064}
CARD=$HERE/out/live
CACHE=${XDG_CACHE_HOME:-$HOME/.cache}/bmapple3

make -s -C "$HERE" -j4 || exit 1

mkdir -p "$CARD"/{roms,disks,harddisks,printer}
if [ -d "$ROMS_DIR" ]; then
    for f in "$ROMS_DIR"/*; do
        case "$f" in
            */apple3.zip|*/a2cffa02.zip|*/a2thunpl.zip|*/a2aplcrd.zip)
                unzip -qoj "$f" -d "$CARD/roms" ;;
            *.rom|*.bin) cp "$f" "$CARD/roms/" ;;
        esac
    done
fi
[ -f "$CARD/roms/apple3.rom" ] || echo "[live] no apple3.rom in $CARD/roms: the Apple III won't start"
for f in "$CACHE"/*.dsk "$CACHE"/*.woz; do
    [ -f "$f" ] && [ ! -f "$CARD/disks/$(basename "$f")" ] && cp "$f" "$CARD/disks/"
done

cd "$CARD" || exit 1
while true; do
    BMAPPLE3_LIVE=$PORT BMAPPLE3_CMDLINE="root=$CARD ${BMAPPLE3_CMDLINE:-}" \
        "$HERE/build/bmapple3_sim" < /dev/null
    status=$?
    [ $status -ne 0 ] && exit $status
    echo "[live] restarting"
    sleep 1
done
