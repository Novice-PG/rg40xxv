# Build notes

## What this repository contains, and where it goes

| Here | In `armbian/build` | State upstream (`main`) |
|---|---|---|
| `board/anbernic-rg40xxv-ddr3.csc` | `config/boards/anbernic-rg40xxv-ddr3.csc` | merged (#11912) |
| `board/anbernic-rg40xxv-i3.conf` | `config/boards/anbernic-rg40xxv-i3.conf` | local overlay, copy it |
| `config/kernel/linux-sunxi64-edge.config` | `config/kernel/linux-sunxi64-edge.config` | merged (#11912) |
| `patch/kernel/archive/sunxi-7.3/` | `patch/kernel/archive/sunxi-7.3/` | merged (#11912) |
| `patch/u-boot/v2026.10-sunxi64/board_anbernic-rg40xxv-ddr3/` | same | merged (#11912) |
| `userpatches/customize-image.sh` | `userpatches/customize-image.sh` | local overlay, copy it |
| `userpatches/rg40xxv/` | `userpatches/rg40xxv/` | local overlay, copy it |

Board support is upstream:

- 6.18 (`BRANCH=current`) — merged in
  [PR #11906](https://github.com/armbian/build/pull/11906), commit
  `ea9eb3dda`.
- 7.3 (`BRANCH=edge`) — merged in
  [PR #11912](https://github.com/armbian/build/pull/11912), merge commit
  `c4d814347` (2026-12-18).

Everything hardware-related (board config, DTS, U-Boot defconfig, kernel
patch set, edge kernel config) is in `armbian/build` `main`; nothing needs to
be copied for either branch. The copies in `config/kernel/` and `patch/` are a
byte-identical reference snapshot of merged `main` for building against an
older `main` or diffing offline.

The upstream board is the LPDDR3 unit (`BOARD=anbernic-rg40xxv-ddr3`). There is
no separate LPDDR4 board upstream; the earlier `RG40XXV_DRAM=ddr4` switch and
`anbernic-rg40xxv.conf` are gone.

## Requirements

- Linux host, `armbian/build` from `main` (or compatible), Docker available.
- About 40 GB free disk and 4 GB RAM.
- The build downloads a kernel tree. If the first build is slow, see
  "Build host problems" below.

## Build

```bash
git clone https://github.com/armbian/build
cd build

# desktop overlay only; hardware support is already in upstream main
cp /path/to/rg40xxv/board/anbernic-rg40xxv-i3.conf config/boards/
cp -a /path/to/rg40xxv/userpatches/* userpatches/

./compile.sh build \
  BOARD=anbernic-rg40xxv-i3 BRANCH=current RELEASE=trixie \
  BUILD_MINIMAL=no BUILD_DESKTOP=no KERNEL_CONFIGURE=no

# 7.3 kernel
./compile.sh build \
  BOARD=anbernic-rg40xxv-i3 BRANCH=edge RELEASE=trixie \
  BUILD_MINIMAL=no BUILD_DESKTOP=no KERNEL_CONFIGURE=no
```

Use `BOARD=anbernic-rg40xxv-ddr3` instead of `anbernic-rg40xxv-i3` for a minimal
image without the desktop.

Output lands in `output/images/`.

### Build only the kernel

To check that the patch set applies without building an image:

```bash
# 6.18 (current)
./compile.sh kernel BOARD=anbernic-rg40xxv-ddr3 BRANCH=current RELEASE=trixie
# 7.3 (edge)
./compile.sh kernel BOARD=anbernic-rg40xxv-ddr3 BRANCH=edge RELEASE=trixie
```

Both branches are supported; pick `BRANCH=current` for 6.18 or `BRANCH=edge`
for 7.3 wherever you build.

## Flash and first boot

Write the image to a microSD card:

```bash
sudo dd if=output/images/Armbian-*.img of=/dev/sdX bs=4M status=progress conv=fsync
```

The image boots to the desktop with autologin. Default credentials are
`anbernic:anbernic` and `root:root`; change them on first use.

## Variations

- `BOARD=anbernic-rg40xxv-ddr3` builds the minimal (no desktop) image.
- `BUILD_MINIMAL=yes` drops the desktop and most packages.
- The desktop image adds i3, the on-screen keyboard, the launcher, the emulator
  stack and the vendor panel firmware. All of it comes from
  `userpatches/rg40xxv/`.

## Kernel patch snapshot

`patch/kernel/archive/sunxi-7.3/`, `patch/u-boot/`, `config/kernel/` and
`board/anbernic-rg40xxv-ddr3.csc` are byte-identical to `armbian/build` `main`
at merge commit `c4d814347` ([PR #11912](https://github.com/armbian/build/pull/11912),
merged 2026-12-18): the 24 patches, the two DTS files, the U-Boot defconfig
patch, `series.conf` (post-merge version, including other PRs' unrelated
patch renames) and `linux-sunxi64-edge.config`. When `main` moves, refresh
this directory from `main` instead of editing patches here.

The USB-C OTG role-switch fix (`drv-phy-sun4i-usb-fix-otg-host-mode.patch`)
is part of the snapshot. It is hardware-verified on the device: USB-C to a PC
gives `usb0-vbus=0`, an OTG hub plus stick enumerates and reports
`usb0-vbus=1`, and unplugging returns to `usb0-vbus=0` with the UDC detached.

## Local rescue console (not upstream)

`local/bsp/` holds a USB-C rescue console (serial + `192.168.77.1`) that is
deliberately kept out of the upstream PRs. The handheld has no UART header and
no keyboard, so this is the recovery path when networking is broken. See
`local/bsp/README.md` for the files and the one-line board hook that enables
the service.

## Build host problems seen in practice

- **`/tmp` runs out of inodes.** Browser caches on the same volume can fill it
  and then the rootfs unpack fails.
- **GHCR kernel bundle stalls.** The build pulls a ~340 MB shallow kernel git
  tarball from `ghcr.io`. On a slow international link the pull can fail with
  `PROTOCOL_ERROR`. Options: retry, use a domestic git mirror to clone
  `linux-stable` at the required tag into `cache/git-bare/shallow-kernel-<ver>`
  (`6.18` for `current`, `7.3` for `edge`), or pre-seed
  `cache/git-bundles/kernel/linux-shallow-<ver>.git.tar`.
- **`raw.githubusercontent.com` unreachable.** Set
  `GITHUB_MIRROR=ghproxy GHPROXY_ADDRESS=<proxy>` if your network blocks it,
  otherwise U-Boot version detection fails.
- **Patch rejects after an upstream bump.** Armbian rebases the sunxi patch
  stack regularly; a hunks offset is fine, a failed hunk means the patch needs
  a refresh.
