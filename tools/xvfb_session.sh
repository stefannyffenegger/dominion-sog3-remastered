#!/usr/bin/env bash
# Run the Wine install on a hidden Xvfb display for automated testing.
#
#   tools/xvfb_session.sh start       start Xvfb + the game (log: $DOMINION_HOME/xvfb_game.log)
#   tools/xvfb_session.sh shot FILE   save a screenshot of the hidden display
#   tools/xvfb_session.sh key KEY...  send keys (xdotool names, e.g. Escape Return)
#   tools/xvfb_session.sh click X Y   left-click at game coordinates
#   tools/xvfb_session.sh stop        stop the game and Xvfb
# With DOMINION_NATIVE=<the native program> (build-linux/src/launcher/dominion) the native
# build runs instead of Wine, on the same game folder; its C: drive is $DOMINION_HOME/native_c,
# with the prefix's Dominion.ini. Not with DOMINION_ISO_ORIGINAL: the original's game
# logic only runs under Wine, so the reference runs of a native round stay there.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
DH=${DOMINION_HOME:-$HOME/.local/share/dominion-remastered}
DISP=${XVFB_DISPLAY:-:99}
SIZE=${XVFB_SIZE:-$("$HERE/desktop_size.sh" "$DH")} # XVFB_SIZE (WxH): another screen size
export WINEPREFIX="$DH/prefix"

case "${1:-}" in
start)
    Xvfb "$DISP" -screen 0 "${SIZE}x24" -nolisten tcp >"$DH/xvfb.log" 2>&1 &
    echo $! >"$DH/xvfb.pid"
    for _ in $(seq 50); do xdpyinfo -display "$DISP" >/dev/null 2>&1 && break; sleep 0.1; done
    if [ -n "${DOMINION_NATIVE:-}" ] && [ -z "${DOMINION_ISO_ORIGINAL:-}" ]; then
        mkdir -p "$DH/native_c/windows"
        [ -f "$DH/native_c/windows/Dominion.ini" ] || cp "$WINEPREFIX/drive_c/windows/Dominion.ini" "$DH/native_c/windows/"
        DISPLAY=$DISP WAYLAND_DISPLAY= SDL_VIDEO_DRIVER=x11 SDL_AUDIO_DRIVER=${SDL_AUDIO_DRIVER:-dummy} DOMINION_NO_VSYNC=1 DOMINION_GAME_DIR="$DH/game" DOMINION_C_DRIVE="$DH/native_c" \
            DOMINION_NO_DIALOGS=1 "$(realpath "$DOMINION_NATIVE")" >"$DH/xvfb_game.log" 2>&1 &
        echo $! >"$DH/native.pid"
    else
        DISPLAY=$DISP WAYLAND_DISPLAY= "$HERE/run_wine.sh" >"$DH/xvfb_game.log" 2>&1 &
    fi
    echo "started on $DISP"
    ;;
shot)
    DISPLAY=$DISP magick import -window root "${2:?file}"
    ;;
key)
    shift; DISPLAY=$DISP xdotool key --delay 150 "$@"
    ;;
click)
    DISPLAY=$DISP xdotool mousemove "${2:?x}" "${3:?y}" sleep 0.2 click 1
    ;;
stop)
    if [ -f "$DH/native.pid" ]; then # asked to close first (a coverage build writes its data then)
        P=$(cat "$DH/native.pid")
        kill -TERM "$P" 2>/dev/null || true
        for _ in $(seq 50); do kill -0 "$P" 2>/dev/null || break; sleep 0.1; done
        kill -KILL "$P" 2>/dev/null || true
        rm -f "$DH/native.pid"
    fi
    wineserver -k 2>/dev/null || true
    [ -f "$DH/xvfb.pid" ] && kill "$(cat "$DH/xvfb.pid")" 2>/dev/null || true
    rm -f "$DH/xvfb.pid"
    ;;
*)
    sed -n '2,9p' "$0"; exit 1
    ;;
esac
