#!/bin/bash
# A41: build the v4l2_request VA-API driver for the cedrus VPU (RG40XXV/H700).
#
# Verified commit (2026-10-04): iconidentify/libva-v4l2_request @ 72bdc51.
# If you bump the fork, re-run the full A41 acceptance (vainfo profiles,
# mpv "Using hardware decoding (vaapi)", Firefox driver mmap + CPU).
#
# Why libva 2.22 is pinned: the VA driver exports __vaDriverInit_<maj>_<min>,
# which must match the *runtime* libva minor. The device ships libva2 2.22.0,
# so building against the host's 2.23 produces __vaDriverInit_1_23 and libva
# on the device refuses to open the driver ("unknown driver name").
# Building libva 2.22 from source into a scratch prefix gives matching
# headers, the right init symbol, and links only against 2.22 symbols.
#
# Host deps: apt install meson ninja-build git pkg-config automake
#            autoconf libtool libdrm-dev
#
# Usage: ./build_v4l2_request.sh <output-dir>
set -euo pipefail
OUT="${1:?usage: $0 <output-dir>}"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

echo "== libva 2.22 (source) =="
git clone --depth 1 --branch 2.22.0 https://github.com/intel/libva "$WORK/libva"
(
	cd "$WORK/libva"
	./autogen.sh --prefix="$WORK/libva222" --disable-static >/dev/null
	make -j"$(nproc)" >/dev/null
	make install >/dev/null
)

echo "== driver fork =="
git clone --depth 1 https://github.com/iconidentify/libva-v4l2_request "$WORK/drv"
(
	cd "$WORK/drv"
	echo "fork commit: $(git rev-parse HEAD)  (verified: 72bdc51)"
	PKG_CONFIG_PATH="$WORK/libva222/lib/pkgconfig" meson setup build
	ninja -C build
	# init symbol must be 1_22 for the device's libva 2.22
	objdump -T build/src/v4l2_request_drv_video.so | grep -q __vaDriverInit_1_22 \
		|| { echo "FATAL: wrong __vaDriverInit_ (libva version mismatch)"; exit 1; }
	# glibc floor must stay below the device's (Debian trixie = 2.41)
	MAXGLIBC=$(objdump -T build/src/v4l2_request_drv_video.so | grep -oE 'GLIBC_[0-9.]+' | sort -Vu | tail -1)
	echo "max glibc: $MAXGLIBC (device trixie = 2.41)"
	install -D -m 755 build/src/v4l2_request_drv_video.so "$OUT/v4l2_request_drv_video.so"
)
echo "== done: $OUT/v4l2_request_drv_video.so =="
