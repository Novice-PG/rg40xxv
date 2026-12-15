# Armbian for the Anbernic RG40XX V

A working Armbian image for the Anbernic RG40XX V (Allwinner H700). The goal is
a small, keyboard-free handheld that boots straight into a usable desktop, runs
RetroArch and PPSSPP with the built-in gamepad, and suspends on the power key.

Status: builds and runs on hardware. 6.18 board support is merged upstream in
`armbian/build` [PR #11806](https://github.com/armbian/build/pull/11806).
7.3 support is proposed in [PR #11889](https://github.com/armbian/build/pull/11889)
(board, DT and edge config) and [PR #11888](https://github.com/armbian/build/pull/11888)
(RTL8821CS SDIO fix); this repository carries the desktop layer, the board
files and the notes.

![Anbernic RG40XX V](images/rg40xxv.png)

## What you get

- **Debian trixie, mainline kernel 6.18** (`sun50iw9` family), U-Boot 2026.10.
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

Two images are produced, one per memory batch. They are not interchangeable:
use `RG40XXV_DRAM=ddr3` (default) for LPDDR3 units and `RG40XXV_DRAM=ddr4` for
LPDDR4 units.

## Build

You need a Linux host with Docker (or a supported native build host) and the
`armbian/build` tree. This repository supplies two board configs and a
`userpatches/` overlay.

```bash
git clone https://github.com/armbian/build
cd build

# copy this repository's files into the build tree
cp /path/to/rg40xxv/board/*.conf config/boards/
cp -a /path/to/rg40xxv/userpatches/* userpatches/

./compile.sh build \
  BOARD=anbernic-rg40xxv-i3 BRANCH=current RELEASE=trixie \
  BUILD_MINIMAL=no BUILD_DESKTOP=no KERNEL_CONFIGURE=no
```

Add `RG40XXV_DRAM=ddr4` before `./compile.sh` for LPDDR4 units. See
[docs/BUILD.md](docs/BUILD.md) for the exact tree layout, kernel patches and
the known build-host issues.

## Repository layout

```
board/                    board configs -> config/boards/
userpatches/
  customize-image.sh      image customization hook
  rg40xxv/                desktop, launcher, emulators, theme, icons, firmware
docs/                     build, hardware and credit notes
images/                   device photo and screenshots
```

The kernel patches, DTS files and U-Boot defconfigs live in the upstream PR
branch (`Novice-PG:rg40xxv-upstream` of `armbian/build`), not here. See
[docs/BUILD.md](docs/BUILD.md).

## Known limitations

- PPSSPP runs at 1x resolution with buffer effects. The mainline Panfrost
  driver cannot use the vendor closed-source Mali stack, so the vendor's
  speed is not reachable. Vulkan does not work.
- The RTL8821CS drops its link when idle. The image ships module options and a
  driver patch for beacon loss and background scan results.
- HDMI output disables the internal panel while connected; there is no
  dual-screen mode.
- LPDDR3 and LPDDR4 units need separate images.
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
6.18 + i3 桌面，开机直接进桌面，手柄操作，能跑 RetroArch、PPSSPP 和 B 站客户端，
支持 HDMI、休眠、亮度、电量。

**关于界面：没有任何 UI 设计。作者不是设计出身，界面只是"能用"的程度。**
图标、配色、间距都是功能性的选择，不是视觉方案。想改的话，GTK CSS、图标和壁纸
都是 `userpatches/rg40xxv/` 下的普通文件，欢迎 PR。

两种内存批次的机器需要分别构建：LPDDR3 用默认参数，LPDDR4 加
`RG40XXV_DRAM=ddr4`。构建方法见 [docs/BUILD.md](docs/BUILD.md)。

镜像默认带开发用密码（`anbernic:anbernic`、`root:root`），方便没有串口时
第一次进系统，联网前请自行修改。
