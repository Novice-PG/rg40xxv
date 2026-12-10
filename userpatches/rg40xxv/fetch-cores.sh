#!/bin/bash
# A145: install aarch64 libretro cores shipped by the libretro buildbot.
#
# Debian trixie only packages a handful of cores; the stock firmware ships
# ~90.  This fetches a curated set covering every console/handheld/arcade
# family we expose in the launcher.  It is incremental: a core already
# present in the destination is left alone, so rebuilds only fetch what is
# missing.  Network failures never fail the image build.
#
# Usage: fetch-cores.sh <dest-dir> [work-dir]
set -u
DEST="${1:-/usr/lib/aarch64-linux-gnu/libretro}"
BASE="https://buildbot.libretro.com/nightly/linux/aarch64/latest"
WORK="${2:-${RG40XXV_CORE_CACHE:-/tmp/rg40xxv-cores}}"
mkdir -p "$DEST" "$WORK" || exit 0

CORES="
fceumm nestopia quicknes mesen snes9x snes9x2010 bsnes bsnes_mercury_balanced
gambatte sameboy gearboy mgba gpsp vba_next melonds desmume mupen64plus_next
parallel_n64 genesis_plus_gx picodrive blastem gearsystem yabasanshiro flycast
pcsx_rearmed mednafen_psx swanstation ppsspp mednafen_pce mednafen_pce_fast
mednafen_supergrafx mednafen_pcfx fbneo fbalpha2012_cps1 fbalpha2012_cps2
fbalpha2012_cps3 neocd mednafen_ngp mame2010 stella prosystem atari800 handy
virtualjaguar hatari vice_x64 vice_xvic bluemsx puae dosbox_pure scummvm
easyrpg prboom retro8 pokemini mednafen_vb mednafen_wswan gw
"

for c in $CORES; do
    [ -f "$DEST/${c}_libretro.so" ] && continue
    rm -rf "$WORK/$c"
    mkdir -p "$WORK/$c"
    if curl -fsSL --retry 3 --retry-delay 2 --max-time 180 \
            -o "$WORK/$c.zip" "$BASE/${c}_libretro.so.zip"; then
        if unzip -oq "$WORK/$c.zip" -d "$WORK/$c"; then
            for so in "$WORK/$c"/*_libretro.so; do
                [ -s "$so" ] && install -m 644 "$so" "$DEST/" || true
            done
        fi
    fi
    rm -rf "$WORK/$c" "$WORK/$c.zip"
done
exit 0
