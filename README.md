# Armbian for the Anbernic RG40XX V

A working Armbian image for the Anbernic RG40XX V (Allwinner H700). The goal is
a small, keyboard-free handheld that boots straight into a usable desktop, runs
RetroArch and PPSSPP with the built-in gamepad, and suspends on the power key.

Status: builds and runs on hardware. Both kernel targets are merged upstream in
`armbian/build`: 6.18 in [PR #11906](https://github.com/armbian/build/pull/11906)
(currently 6.18.68, refreshed in `main` by `c877ac9bd`) and 7.3 in
[PR #11912](https://github.com/armbian/build/pull/11912) (merge commit
`c4d814347`, rewritten against 7.3.9). This repository carries the desktop
layer, the board files and reference snapshots of both hardware support sets.

![Anbernic RG40XX V](images/rg40xxv.png)

## What you get

- **Debian trixie, mainline kernel 6.18 or 7.3** (`sun50iw9` family), U-Boot
  2026.10. 6.18 (now 6.18.68) is `BRANCH=current`, 7.3 (now 7.3.9) is
  `BRANCH=edge`; both board support sets are merged upstream.
- **i3 desktop** at 640x480 with a custom status bar, day/night theme, window
  buttons, and desktop icons that work with a d-pad.
- **On-screen keyboard** with Chinese input (fcitx5 + kimpanel), driven by the
  gamepad, because the device has no keyboard.
- **Gamepad mapping** from the raw H700 joystick to arrow keys, Enter, Escape
  and shortcuts, plus a launcher menu.
- **RetroArch and libretro cores**: NES, SNES, GBA, PS1, arcade, DOS,
  ScummVM and more.
- **PPSSPP** with the vendor `controls.ini` and a direct launch path.
- **Native wiliwili** (Bilibili client) with VPU-accelerated video.
- **HDMI out** with hotplug and automatic resolution, volume keys, brightness,
  battery status, WiFi/Bluetooth status and a power menu.
- **Suspend/resume** on a short power-key press.

## Screenshots

| Desktop | Terminal | Wallpaper |
|---|---|---|
| ![Desktop](images/desktop.png) | ![Terminal](images/terminal.png) | ![Wallpaper](images/wallpaper.png) |

## About the UI

There is no UI design here. The author is not a designer. The interface is
made to be usable on a 640x480 screen with a d-pad, and that is all. Icons,
spacing and colours are functional choices, not a visual concept. If you want
to make it look better, the GTK CSS, icons and wallpapers are plain files under
`userpatches/rg40xxv/`, and pull requests are welcome.

## Hardware

| Part | Detail |
|---|---|
| SoC | Allwinner H700, 4x Cortex-A53 |
| GPU | Mali-G31 MP2 (Panfrost, mainline) |
| RAM | 1 GB LPDDR3 or LPDDR4, two production batches |
| Display | 4" 640x480 IPS, MIPI-DSI, panel init firmware |
| PMIC | AXP717 (battery, charger, power key) |
| WiFi/BT | RTL8821CS (SDIO) |
| Storage | microSD, second microSD slot |
| Video out | mini-HDMI |
| Input | d-pad, ABXY, L1/L2/R1/R2, Start/Select/Menu, analog stick, RGB LED |

The upstream board is the LPDDR3 unit (`BOARD=anbernic-rg40xxv-ddr3`). There is
no separate LPDDR4 board in `armbian/build`; the earlier `RG40XXV_DRAM=ddr4`
switch has been dropped in favour of the upstream configuration.

## Build

You need a Linux host with Docker (or a supported native build host) and the
`armbian/build` tree. Hardware support for both kernel branches is upstream in
`main`; this repository supplies the i3 desktop board config and the
`userpatches/` overlay.

```bash
git clone https://github.com/armbian/build
cd build

# desktop overlay only; board support is already in upstream main
cp /path/to/rg40xxv/board/anbernic-rg40xxv-i3.conf config/boards/
cp -a /path/to/rg40xxv/userpatches/* userpatches/

./compile.sh build \
  BOARD=anbernic-rg40xxv-i3 BRANCH=current RELEASE=trixie \
  BUILD_MINIMAL=no BUILD_DESKTOP=no KERNEL_CONFIGURE=no
```

`BRANCH=current` builds 6.18 and `BRANCH=edge` builds 7.3. For a minimal image
without the desktop use `BOARD=anbernic-rg40xxv-ddr3` and copy nothing. See
[docs/BUILD.md](docs/BUILD.md) for the exact tree layout, kernel patches and
the known build-host issues.

## Repository layout

```
board/                    i3 board config -> config/boards/
config/kernel/            reference copies of upstream 6.18/7.3 kernel configs
config/optional/boards/anbernic-rg40xxv-ddr3/
                          reference copy of upstream bsp-cli files
patch/kernel/archive/sunxi-6.18/ reference copy of upstream 6.18 patches + DTS
patch/kernel/archive/sunxi-7.3/  reference copy of upstream 7.3 patches + DTS
patch/u-boot/             reference copy of upstream U-Boot defconfig patch
userpatches/
  customize-image.sh      image customization hook
  rg40xxv/                desktop, launcher, emulators, theme, icons, firmware
docs/                     build, hardware and credit notes
images/                   device photo and screenshots
local/                    local rescue console, not part of the upstream PR
```

`board/anbernic-rg40xxv-i3.conf` sources the upstream
`anbernic-rg40xxv-ddr3.csc` for all hardware settings; the `armbian-bsp-cli`
board files (WiFi, suspend, joypad hwdb, audio, RGB, panel firmware, cpufreq
boost) come from the same upstream board and are mirrored under
`config/optional/boards/anbernic-rg40xxv-ddr3/`. The `config/` and `patch/`
trees are byte-identical snapshots of the hardware support in `armbian/build`
`main` at `c4d814347`: board config and bsp-cli from
[PR #11806](https://github.com/armbian/build/pull/11806),
`patch/kernel/archive/sunxi-6.18/` and
`config/kernel/linux-sunxi64-current.config` from
[PR #11906](https://github.com/armbian/build/pull/11906) (refreshed against
6.18.68), and `patch/kernel/archive/sunxi-7.3/` plus
`config/kernel/linux-sunxi64-edge.config` from
[PR #11912](https://github.com/armbian/build/pull/11912) (rewritten against
7.3.9). Current `main` already contains them, so the copies are only needed to
build against an older `main` or to diff offline.

## Known limitations

- PPSSPP runs at 1x resolution with buffer effects. The mainline Panfrost
  driver cannot use the vendor closed-source Mali stack, so the vendor's
  speed is not reachable. Vulkan does not work.
- The RTL8821CS drops its link when idle. The image ships module options and a
  driver patch for beacon loss and background scan results.
- HDMI output disables the internal panel while connected; there is no
  dual-screen mode.
- The upstream board config covers the LPDDR3 unit only; LPDDR4 units need a
  board config that is not part of `armbian/build` yet.
- The image ships development credentials (`anbernic:anbernic`,
  `root:root`) so a fresh flash is reachable without a serial console. Change
  them before putting the device on an untrusted network.

## Credits

This is glue work on top of other people's projects: Armbian, ROCKNIX, the
mainline Linux sunxi and Panfrost developers, kikuchan98's panel driver and
firmware generator, PPSSPP, RetroArch and libretro. See
[docs/CREDITS.md](docs/CREDITS.md) for details and licenses.

## License

The board integration and scripts in this repository are GPL-2.0, matching
`armbian/build`. Third-party components keep their own licenses; see
[docs/CREDITS.md](docs/CREDITS.md).

---

## 中文简介

给 Anbernic RG40XX V（全志 H700）做的 Armbian 镜像：Debian trixie + 主线内核
6.18（`BRANCH=current`）或 7.3（`BRANCH=edge`）+ i3 桌面，开机直接进桌面，手柄操作，
能跑 RetroArch、PPSSPP 和 B 站客户端，支持 HDMI、休眠、亮度、电量。

**关于界面：没有任何 UI 设计。作者不是设计出身，界面只是"能用"的程度。**
图标、配色、间距都是功能性的选择，不是视觉方案。想改的话，GTK CSS、图标和壁纸
都是 `userpatches/rg40xxv/` 下的普通文件，欢迎 PR。

上游板级配置对应 LPDDR3 批次（`BOARD=anbernic-rg40xxv-ddr3`）；LPDDR4 批次目前
没有上游板级配置，旧的 `RG40XXV_DRAM=ddr4` 开关已移除。构建方法见
[docs/BUILD.md](docs/BUILD.md)。

镜像默认带开发用密码（`anbernic:anbernic`、`root:root`），方便没有串口时
第一次进系统，联网前请自行修改。
