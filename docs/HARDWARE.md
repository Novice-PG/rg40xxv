# Hardware notes

Upstream support: mainline 6.18.68 (`BRANCH=current`) and 7.3.9
(`BRANCH=edge`), both via `BOOTPATCHDIR="v2026.10-sunxi64"` and
`BOOTBRANCH_BOARD="tag:v2026.10"`.

The board userspace files live upstream in
`config/optional/boards/anbernic-rg40xxv-ddr3/_packages/bsp-cli/` (WiFi
options, NetworkManager dispatcher, suspend rules, joypad hwdb, audio mixer
defaults, RGB helper, cpufreq boost and panel firmware). They are mirrored
byte-identically under `config/optional/` in this repository.

## Device

| Part | Detail |
|---|---|
| SoC | Allwinner H700 (sun50iw9), 4x Cortex-A53 |
| GPU | Mali-G31 MP2, Panfrost on mainline |
| VPU | Cedrus, H.264/HEVC decode through V4L2 stateless |
| RAM | 1 GB LPDDR3 or LPDDR4 (two production batches) |
| Display | 4" 640x480 IPS, MIPI-DSI, 2-lane |
| Touch | none |
| PMIC | AXP717 |
| Charger | AXP717 |
| WiFi/BT | RTL8821CS, SDIO, shared antenna |
| Audio | H700 codec, speaker, 3.5 mm jack |
| Storage | microSD slot 1 (boot), microSD slot 2 |
| Video out | mini-HDMI |
| Input | d-pad, ABXY, L1/L2/R1/R2, Start, Select, Menu, analog stick, RGB LED |

## Memory batches

Anbernic shipped the board with LPDDR3 and later with LPDDR4. The DRAM setup
lives in the U-Boot defconfig, so the images are not interchangeable. Upstream
`armbian/build` carries the LPDDR3 board only:

- `anbernic_rg40xxv_ddr3_defconfig` — LPDDR3 (upstream, 6.18 and 7.3)

LPDDR4 is not part of upstream; the older local `RG40XXV_DRAM=ddr4` switch is
not carried here.

## Panel

Two panel batches exist. They share the panel driver but need different init
sequences:

- `anbernic,rg40xx-panel.panel`
- `anbernic,rg40xx-v2-panel.panel`

The default device tree uses the v2 firmware. The `.panel` files are generated
from the panel vendor's init sequence with kikuchan98's panel firmware
generator; they live in `bsp-cli` under `lib/firmware/panels/`, alongside
`README.rg40xxv` recording the ROCKNIX source and license note.

## Power and suspend

Pressing the power key briefly suspends the device. The image ships logind and
sleep configuration so that:

- a short press suspends, a long press powers off,
- the panel and the display pipeline are gated across suspend,
- the LCD pads are released while the panel is off (avoids leakage),
- the USB PHY clock that was enabled during probe is disabled again.

## WiFi

The RTL8821CS sleeps deeply when idle, which makes mac80211 miss beacons and
drop the link. The image ships:

- `rtw88_core disable_lps_deep=Y`
- longer `beacon_loss_count` / `probe_wait_ms`
- scan MAC randomisation off
- power save off on every connect
- a driver patch that stops the chip from hiding neighbour access points from
  scan results (`drv-net-wireless-rtw88-sdio-fix-interrupt-storm.patch`,
  present in both the 6.18 and 7.3 upstream patch sets)

## HDMI

Inserting a cable switches output to HDMI and turns the internal panel off.
The resolution follows the EDID. Removing the cable restores the panel. Both
outputs are driven by the same DRM device, so there is no dual-screen mode.

## Controls and LED

- The analog stick is sampled through one ADC channel and an external mux; the
  ROCKNIX single-ADC driver exposes it as a normal input device with force
  feedback.
- The RGB LED around the stick is driven over UART5 (`/dev/ttyS2`, 115200
  8N1) by an MCU. The userspace helper refreshes it at about 15 fps; slower
  update rates trip the MCU watchdog and the LED turns off.
