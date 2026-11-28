#!/bin/bash
#
# Runs BMTRS80 in the host simulator in real time, shown in a web page:
#
#   tools/hostsim/live.sh [ROMS_DIRECTORY] [PORT]
#
# then open http://127.0.0.1:PORT/ (default port 8064). The simulator's SD
# card is tools/hostsim/out/live, set up as the Pi's: the ROMs in its roms
# folder (those in ROMS_DIRECTORY, unzipped if they are MAME's trs80l2.zip
# and trs80m3.zip; without them it is a Model 4P on SDLTRS's free boot
# ROM), and LS-DOS 6.3.1 in its disks folder if the tests fetched it into
# ~/.cache/bmtrs80. Choosing Reboot (or Shut Down) in the menu starts it
# again. Ctrl+C stops it.
#
set -u

HERE=$(cd "$(dirname "$0")" && pwd)
ROMS_DIR=${1:-}
PORT=${2:-8064}
CARD=$HERE/out/live

make -s -C "$HERE" -j4 || exit 1

mkdir -p "$CARD"/{roms,disks,programs,cassettes,states}
if [ -n "$ROMS_DIR" ]; then
    for f in "$ROMS_DIR"/*; do
        case "$f" in
            *trs80l2.zip|*trs80m3.zip) unzip -qoj "$f" -x '*/*' -d "$CARD/roms" ;;
            *.zip) ;;
            *) cp "$f" "$CARD/roms/" 2>/dev/null ;;
        esac
    done
fi
if [ ! -f "$CARD/disks/ld4-631.dsk" ] && [ -f "$HOME/.cache/bmtrs80/ld4-631.zip" ]; then
    unzip -qo "$HOME/.cache/bmtrs80/ld4-631.zip" ld4-631.dsk -d "$CARD/disks"
    chmod u+w "$CARD/disks/ld4-631.dsk"
fi

cd "$CARD" || exit 1
while true; do
    BMTRS80_LIVE=$PORT BMTRS80_CMDLINE="root=$CARD ${BMTRS80_CMDLINE:-}" \
        "$HERE/build/bmtrs80_sim" < /dev/null
    status=$?
    [ $status -ne 0 ] && exit $status
    echo "[live] restarting"
    sleep 1
done
