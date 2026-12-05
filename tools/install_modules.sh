#!/usr/bin/env bash
# Copy our rebuilt modules into an installed game, keeping the originals as *.orig.
#
#   tools/install_modules.sh [game_dir] [build_dir]     install every module we have built
#   tools/install_modules.sh --restore [game_dir]       put the original modules back
#
# game_dir defaults to $DOMINION_HOME/game, build_dir to ./build
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
DH=${DOMINION_HOME:-$HOME/.local/share/dominion-remastered}
MODULES="BmpFont.r32 Smacker.r32 WAVEPLAY.R32 NETPLAY.R32 Rtlib32.dll ISO.R32 dominion.exe"

if [ "${1:-}" = --restore ]; then
    GAME=${2:-$DH/game}
    # only our modules: the byte-patched files (patch_game.py) stay patched
    for name in $MODULES; do
        orig=$GAME/$name.orig
        [ -e "$orig" ] || continue
        cp -p "$orig" "$GAME/$name"
        echo "restored $name"
    done
    rm -f "$GAME/WAVEPLAY_orig.R32" "$GAME/Rtlib32_orig.dll" "$GAME/Rtlib32_orig.dll.orig" "$GAME/ISO_orig.dll" "$GAME/ISO_shell.R32"
    # the original WAVEPLAY needs the no-CD patch again
    python3 -I "$HERE/patch_game.py" "$GAME" >/dev/null
    exit 0
fi

GAME=${1:-$DH/game}
BUILD=${2:-$(dirname "$HERE")/build}
[ -d "$GAME" ] || { echo "game folder not found: $GAME"; exit 1; }

install_one() { # built file, name in game folder
    local src=$1 dst=$GAME/$2
    [ -f "$src" ] || return 0
    [ -f "$dst.orig" ] || cp -p "$dst" "$dst.orig"
    cp "$src" "$dst"
    echo "installed $2"
}
install_one "$BUILD/src/bmpfont/BmpFont.r32" BmpFont.r32
install_one "$BUILD/src/smacker/Smacker.r32" Smacker.r32
install_one "$BUILD/src/waveplay/WAVEPLAY.R32" WAVEPLAY.R32
install_one "$BUILD/src/netplay/NETPLAY.R32" NETPLAY.R32
# our launcher (the original's resources are not used: the engine takes its own from
# Rtlib32_orig.dll)
install_one "$BUILD/src/launcher/dominion.exe" dominion.exe
# the build on SDL3 (DOM_WINDOWS_SDL) has its platform layer as a DLL; another build's
# modules don't use them, so they go when it is installed
if [ -f "$BUILD/src/platform/platform.dll" ]; then
    cp "$BUILD/src/platform/platform.dll" /usr/i686-w64-mingw32/sys-root/mingw/bin/SDL3.dll "$GAME/"
    echo "installed platform.dll, SDL3.dll"
else
    rm -f "$GAME/platform.dll" "$GAME/SDL3.dll"
fi
# The engine: ours wraps the original, which it loads as Rtlib32_orig.dll. The .orig
# backup is the unpatched original; patch_game.py patches the wrapped copy.
if [ -f "$BUILD/src/rtlib/Rtlib32.dll" ]; then
    install_one "$BUILD/src/rtlib/Rtlib32.dll" Rtlib32.dll
    cp -p "$GAME/Rtlib32.dll.orig" "$GAME/Rtlib32_orig.dll"
    python3 -I "$HERE/patch_game.py" "$GAME" palette | grep -v "already patched" || true
fi

# The game logic: ours maps the original as data (ISO_orig.dll: its globals, strings and
# tables). ISO_shell.R32, test-only, runs the original's code for the reference runs
# (DOMINION_ISO_ORIGINAL); its forwards need the .dll name too.
if [ -f "$BUILD/src/iso/ISO.R32" ]; then
    install_one "$BUILD/src/iso/ISO.R32" ISO.R32
    cp -p "$GAME/ISO.R32.orig" "$GAME/ISO_orig.dll"
    [ -f "$BUILD/src/iso/ISO_shell.R32" ] && cp -p "$BUILD/src/iso/ISO_shell.R32" "$GAME/ISO_shell.R32"
fi

if [ -f "$BUILD/src/waveplay/WAVEPLAY.R32" ]; then
    rm -f "$GAME/WAVEPLAY_orig.R32" # left over from the step-1 module
    # music ripped with tools/rip_music.sh
    if [ -d "$DH/music" ] && [ ! -e "$GAME/music" ]; then
        ln -s ../music "$GAME/music"
        echo "linked music from $DH/music"
    fi
    [ -e "$GAME/music" ] || echo "no music found: rip it with tools/rip_music.sh"
fi
