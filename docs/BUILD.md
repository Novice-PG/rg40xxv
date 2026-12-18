# Build notes

## What this repository contains, and where it goes

| Here | In `armbian/build` | State upstream (`main`) |
|---|---|---|
| `board/anbernic-rg40xxv-ddr3.csc` | `config/boards/anbernic-rg40xxv-ddr3.csc` | merged (#11806, edge enabled #11912) |
| `board/anbernic-rg40xxv-i3.conf` | `config/boards/anbernic-rg40xxv-i3.conf` | local overlay, copy it |
| `config/kernel/linux-sunxi64-current.config` | same | merged (#11806), 6.18 |
| `config/kernel/linux-sunxi64-edge.config` | same | merged (#11912), 7.3 |
| `config/optional/boards/anbernic-rg40xxv-ddr3/` | same | merged (#11806), bsp-cli |
| `patch/kernel/archive/sunxi-6.18/` | `patch/kernel/archive/sunxi-6.18/` | merged (#11906), refreshed to 6.18.68 |
| `patch/kernel/archive/sunxi-7.3/` | `patch/kernel/archive/sunxi-7.3/` | merged (#11912), rewritten to 7.3.9 |
| `patch/u-boot/v2026.10-sunxi64/board_anbernic-rg40xxv-ddr3/` | same | merged (#11912) |
| `userpatches/customize-image.sh` | `userpatches/customize-image.sh` | local overlay, copy it |
| `userpatches/rg40xxv/` | `userpatches/rg40xxv/` | local overlay, copy it |

Board support is upstream:

- 6.18 (`BRANCH=current`) — merged in
  [PR #11906](https://github.com/armbian/build/pull/11906), commit
  `ea9eb3dda`; later refreshed in `main` against 6.18.68 (`c877ac9bd`,
  `34efae4a2`, `d7d6de28a`, `39c53c617`, `85b8b0cb3`): the board DTS is
  standalone and the patches are named by purpose. This repository mirrors
  that current 6.18 file set.
- 7.3 (`BRANCH=edge`) — merged in
  [PR #11912](https://github.com/armbian/build/pull/11912), merge commit
  `c4d814347` (2026-12-18), rewritten against 7.3.9.

Everything hardware-related (board config, bsp-cli files, DTS, U-Boot
defconfig, kernel patch sets, current/edge kernel configs) is in
`armbian/build` `main`; nothing needs to be copied for either branch. The
copies in `config/` and `patch/` are a byte-identical reference snapshot of
merged `main` for building against an older `main` or diffing offline.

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
- The desktop image adds i3, the on-screen keyboard, the launcher and the
  emulator stack from `userpatches/rg40xxv/`. Hardware files including the
  panel firmware are installed by the upstream `bsp-cli` board package.

## Hardware snapshot

`config/kernel/linux-sunxi64-current.config`,
`config/kernel/linux-sunxi64-edge.config`,
`config/optional/boards/anbernic-rg40xxv-ddr3/`,
`patch/kernel/archive/sunxi-6.18/`, `patch/kernel/archive/sunxi-7.3/`,
`patch/u-boot/` and `board/anbernic-rg40xxv-ddr3.csc` are byte-identical to
`armbian/build` `main` at `c4d814347` (2026-12-18):

- `config/optional/boards/anbernic-rg40xxv-ddr3/_packages/bsp-cli/`: the 16
  bsp-cli files merged in [PR #11806](https://github.com/armbian/build/pull/11806)
  — WiFi modprobe and NetworkManager setup, suspend rules, joypad hwdb, audio
  mixer defaults, RGB helper, cpufreq boost, and the two panel firmware files
  with their README.
- `config/kernel/linux-sunxi64-current.config`: the 6.18 config including the
  board options added in PR #11806 (`CONFIG_ROCKNIX_SINGLEADC_JOYPAD=m`,
  `CONFIG_DRM_PANEL_MIPI=y`, `CONFIG_BACKLIGHT_PWM=y`, ...).
- `sunxi-6.18/`: the current 6.18 file set from
  [PR #11906](https://github.com/armbian/build/pull/11906) after the
  post-merge cleanup and rewrite against 6.18.68 — 34 purpose-named patches,
  both DTS files and `series.conf`.
- `sunxi-7.3/` and `config/kernel/linux-sunxi64-edge.config`: the
  [PR #11912](https://github.com/armbian/build/pull/11912) set rewritten
  against 7.3.9 — 24 patches, both DTS files and `series.conf` (post-merge
  version, including other PRs' unrelated patch renames).
- `patch/u-boot/`: the corresponding U-Boot defconfig patch.

When `main` moves, refresh these directories from `main` instead of editing
patches here.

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
