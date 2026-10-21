#!/bin/bash
#
# Runs BMTI994A in the host simulator in real time, shown in a web page:
#
#   tools/hostsim/live.sh [ROMS_DIRECTORY] [PORT]
#
# then open http://127.0.0.1:PORT/ (default port 8064). The simulator's SD
# card is tools/hostsim/out/live, set up as the Pi's: the TI's ROMs in its
# roms folder (those in ROMS_DIRECTORY, unzipped if they are MAME's
# ti99_*.zip sets; without it, the tests' stand-in console ROM), cartridges
# in cartridges, disk images in disks. Choosing Reboot (or Shut Down) in
# the menu starts it again. Ctrl+C stops it.
#
set -u

HERE=$(cd "$(dirname "$0")" && pwd)
ROMS_DIR=${1:-}
PORT=${2:-8064}
CARD=$HERE/out/live

make -s -C "$HERE" -j4 || exit 1

mkdir -p "$CARD"/{roms,cartridges,disks,snapshots}
if [ -n "$ROMS_DIR" ]; then
    for f in "$ROMS_DIR"/*; do
        case "$f" in
            *ti99_4a.zip|*ti99_speech.zip|*ti99_fdc.zip) unzip -qoj "$f" -x '*/*' -d "$CARD/roms" ;;
            *.zip) ;;
            *) cp "$f" "$CARD/roms/" 2>/dev/null ;;
        esac
    done
elif [ -z "$(ls "$CARD/roms")" ]; then
    python3 "$HERE/make_test_rom.py" "$CARD/roms" || exit 1
fi

cd "$CARD" || exit 1
while true; do
    BMTI994A_LIVE=$PORT BMTI994A_CMDLINE="root=$CARD ${BMTI994A_CMDLINE:-}" \
        "$HERE/build/bmti994a_sim" < /dev/null
    status=$?
    [ $status -ne 0 ] && exit $status
    echo "[live] restarting"
    sleep 1
done
