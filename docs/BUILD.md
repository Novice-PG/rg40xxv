# Build notes

## What this repository contains, and where it goes

| Here | In `armbian/build` |
|---|---|
| `board/anbernic-rg40xxv.conf` | `config/boards/anbernic-rg40xxv.conf` |
| `board/anbernic-rg40xxv-i3.conf` | `config/boards/anbernic-rg40xxv-i3.conf` |
| `userpatches/customize-image.sh` | `userpatches/customize-image.sh` |
| `userpatches/rg40xxv/` | `userpatches/rg40xxv/` |

Kernel and bootloader support lives in `armbian/build` `main`:

- 6.18 (`BRANCH=current`) — merged in
  [PR #11806](https://github.com/armbian/build/pull/11806):
  `patch/kernel/archive/sunxi-6.18/patches.armbian/` with the panel, TCON,
  PWM, joypad, AXP717, USB, SD, suspend and OPP patches,
  `patch/kernel/archive/sunxi-6.18/dt_64/` with the two DTS files (v1 and v2
  panel), and `patch/u-boot/v2026.10-sunxi64/board_rg40xxv/` with the two
  defconfigs, one per memory batch.
- 7.3 (`BRANCH=edge`) — proposed in
  [PR #11889](https://github.com/armbian/build/pull/11889): the same board
  support ported to `patch/kernel/archive/sunxi-7.3/`, plus
  `config/kernel/linux-sunxi64-edge.config`. The RTL8821CS SDIO fix for 7.3
  is [PR #11888](https://github.com/armbian/build/pull/11888); 6.18 already
  has it through #11868.

Both targets are enabled in the board configs (`KERNEL_TARGET="current,edge"`).
Until the 7.3 PRs are merged, build 7.3 from the PR branches.

## Requirements

- Linux host, `armbian/build` from `main` (or compatible), Docker available.
- About 40 GB free disk and 4 GB RAM.
- The build downloads a kernel tree. If the first build is slow, see
  "Build host problems" below.

## Build

```bash
git clone https://github.com/armbian/build
cd build

# board configs and userpatches from this repository
cp /path/to/rg40xxv/board/*.conf config/boards/
cp -a /path/to/rg40xxv/userpatches/* userpatches/

# LPDDR3 units (default)
./compile.sh build \
  BOARD=anbernic-rg40xxv-i3 BRANCH=current RELEASE=trixie \
  BUILD_MINIMAL=no BUILD_DESKTOP=no KERNEL_CONFIGURE=no

# LPDDR4 units
RG40XXV_DRAM=ddr4 ./compile.sh build \
  BOARD=anbernic-rg40xxv-i3 BRANCH=current RELEASE=trixie \
  BUILD_MINIMAL=no BUILD_DESKTOP=no KERNEL_CONFIGURE=no
```

Use `BOARD=anbernic-rg40xxv` instead of `anbernic-rg40xxv-i3` for a minimal
image without the desktop.

Output lands in `output/images/`, with `-ddr3` or `-ddr4` in the file name.

### Build only the kernel

To check that the patch set applies without building an image:

```bash
./compile.sh kernel BOARD=anbernic-rg40xxv BRANCH=current RELEASE=trixie
```

## Flash and first boot

Write the image to a microSD card:

```bash
sudo dd if=output/images/Armbian-*.img of=/dev/sdX bs=4M status=progress conv=fsync
```

The image boots to the desktop with autologin. Default credentials are
`anbernic:anbernic` and `root:root`; change them on first use.

## Variations

- `RG40XXV_DRAM=ddr4` selects the LPDDR4 U-Boot defconfig. There is no runtime
  detection; the wrong image does not boot.
- `BUILD_MINIMAL=yes` drops the desktop and most packages.
- The desktop image adds i3, the on-screen keyboard, the launcher, the emulator
  stack and the vendor panel firmware. All of it comes from
  `userpatches/rg40xxv/`.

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
  `linux-stable` at the required tag into `cache/git-bare/shallow-kernel-6.18`,
  or pre-seed `cache/git-bundles/kernel/linux-shallow-6.18.git.tar`.
- **`raw.githubusercontent.com` unreachable.** Set
  `GITHUB_MIRROR=ghproxy GHPROXY_ADDRESS=<proxy>` if your network blocks it,
  otherwise U-Boot version detection fails.
- **Patch rejects after an upstream bump.** Armbian rebases the sunxi patch
  stack regularly; a hunks offset is fine, a failed hunk means the patch needs
  a refresh.
