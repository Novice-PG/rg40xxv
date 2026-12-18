# Credits and licenses

This repository is board glue. Almost all of the hard work belongs to other
projects. Files copied or adapted from them keep their original licenses.

## Build framework and board support

- **Armbian build framework** — GPL-2.0.
  <https://github.com/armbian/build>
  The board configs, `customize-image.sh` and the packaging rules follow the
  framework's conventions and are GPL-2.0.

- **U-Boot** — GPL-2.0+. The two defconfigs are configuration data for the
  H700 sunxi64 target.

## Kernel work

- **ROCKNIX** — GPL-2.0. The H700 kernel patch stack, the single-ADC joypad
  driver and the H700 device trees originate here.
  <https://github.com/ROCKNIX>

- **kikuchan98** — GPL-2.0. The generic MIPI-DPI-SPI panel driver
  (`panel-mipi-dpi-spi`) and the panel firmware generator.
  <https://github.com/kikuchan98>

- **Linux sunxi, DRM, Panfrost and ASoC maintainers** — GPL-2.0. The patches
  touch their subsystems and carry their code.

- **Panel init firmware** (`lib/firmware/panels/*.panel`) — generated data
  distributed by ROCKNIX (ROCKNIX licenses the files it wrote under GPL-2.0;
  see `config/optional/boards/anbernic-rg40xxv-ddr3/_packages/bsp-cli/lib/firmware/panels/README.rg40xxv`).
  It is produced from the panel vendor's init sequence with kikuchan98's
  generator; the panel makers publish no command values.

- **Realtek RTL8821CS firmware** — not included. `firmware-realtek` in Debian
  provides `rtl8821cs_fw.bin` and `rtl8821cs_config.bin`. If your distribution
  lacks them, install that package.

## Applications and assets

- **RetroArch** — GPL-3.0. <https://www.retroarch.com>
- **libretro cores** — each core keeps its own license (mostly GPL-2.0).
- **PPSSPP** — GPL-2.0+. The build downloads the official AppImage; the
  `.ini` files here are configuration only.
- **wiliwili** — GPL-3.0. <https://github.com/xfangfang/wiliwili>
  `wiliwili-native.tar.xz` is a build of it with its own resources.
- **ffmpeg with V4L2 request support** — GPL-2.0+. The `.deb` in
  `userpatches/rg40xxv/` is built from source with
  `build_v4l2_request.sh`.
- **libva-v4l2-request** — MIT. `v4l2_request_drv_video.so`.
- **i3, i3status, rofi, dmenu, picom, pcmanfm, featherpad** — MIT / GPL / BSD
  as per each project.
- **Firefox ESR** — MPL-2.0. Only preferences are shipped.
- **fcitx5, kimpanel** — LGPL-2.1+ / GPL-2.0+.
- **fastfetch** — MIT. `fastfetch-aarch64` is a prebuilt binary.
- **fonts** — DejaVu (Bitstream Vera license), Noto Sans CJK (SIL OFL 1.1),
  Terminus (SIL OFL 1.1).
- **icon themes** — Adwaita and hicolor keep their upstream licenses. The
  per-app icons under `icons/` are original artwork made for this project.

## Trademarks

Anbernic, RG40XX V, and the console names used by the launcher belong to their
owners. This project is not affiliated with Anbernic.
