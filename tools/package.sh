#!/usr/bin/env bash
# Makes the release archives from both builds (docs/INSTALL.md):
#   dist/dominion-sog3-VERSION-linux.tar.gz   dominion-setup + program/dominion (needs the
#                                             distribution's 32-bit SDL3: SDL3.i686)
#   dist/dominion-sog3-VERSION-windows.zip    dominion-setup.exe + SDL3.dll + program/ (our
#                                             dominion.exe and modules)
# usage: tools/package.sh VERSION
# Builds first: build (cmake/mingw32.cmake, with mingw32-SDL3 for the installer) and
# build-linux (cmake/linux32.cmake). No game data goes into the archives.
set -euo pipefail
V=${1:?usage: package.sh VERSION}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
cmake --build build -j8 >/dev/null
cmake --build build-linux -j8 >/dev/null
OUT=$ROOT/dist
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$OUT"

readme() { # system
    cat <<TXT
Dominion: Storm Over Gift 3 - Remastered $V ($1)
https://github.com/stefannyffenegger/dominion-sog3-remastered

You need your own copy of the game: the English Windows release (v1.1), as its two
discs or disc images (DOMINION1.iso, DOMINION2.iso). Nothing of the game is included.

Install: run dominion-setup and follow it. It asks for disc 1 and disc 2 (an image file,
or the disc itself), unpacks the game, and can rip the music from the physical discs
(disc images usually don't have it) or open the folder for music ripped before.

Full screen by default; Alt+Enter switches to a window. See docs/INSTALL.md in the
repository for details. Licensed under the GNU GPL v3 (LICENSE).
TXT
}

# Linux
L=$T/dominion-sog3-$V-linux
mkdir -p "$L/program"
cp build-linux/src/setup/dominion-setup "$L/"
cp build-linux/src/launcher/dominion "$L/program/"
strip "$L/dominion-setup" "$L/program/dominion"
cp LICENSE "$L/"
readme "Linux, 32-bit: needs SDL3.i686" >"$L/README.txt"
tar -C "$T" -czf "$OUT/dominion-sog3-$V-linux.tar.gz" "dominion-sog3-$V-linux"

# Windows
W=$T/dominion-sog3-$V-windows
mkdir -p "$W/program"
cp build/src/setup/dominion-setup.exe /usr/i686-w64-mingw32/sys-root/mingw/bin/SDL3.dll "$W/"
for m in launcher/dominion.exe rtlib/Rtlib32.dll iso/ISO.R32 netplay/NETPLAY.R32 waveplay/WAVEPLAY.R32 \
         bmpfont/BmpFont.r32 smacker/Smacker.r32; do
    cp "build/src/$m" "$W/program/"
done
i686-w64-mingw32-strip "$W/dominion-setup.exe"
cp LICENSE "$W/LICENSE.txt"
readme "Windows" | sed 's/$/\r/' >"$W/README.txt"
(cd "$T" && rm -f "$OUT/dominion-sog3-$V-windows.zip" && zip -qr "$OUT/dominion-sog3-$V-windows.zip" "dominion-sog3-$V-windows")

ls -la "$OUT"
