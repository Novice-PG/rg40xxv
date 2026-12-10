# RG40XXV ROM 目录说明

启动器按平台扫描两个固定位置，**新游戏/新平台目录会被自动识别**（每次进入
平台都重新扫描，不需要改配置或重建索引）：

1. 内置卡（可写，放新游戏用）：`/mnt/roms/<平台>/`
2. 第二卡槽（只读，原厂 ROM 卡）：`/mnt/sd2/Roms/<平台>/`

## 平台目录名

| 平台 | 目录 | 默认核心 |
|---|---|---|
| FC/NES | FC | fceumm |
| SFC/SNES | SFC | snes9x |
| MD/Genesis | MD | genesis_plus_gx |
| GB | GB | gambatte |
| GBC | GBC | gambatte |
| GBA | GBA | mgba |
| PS1 | PS | pcsx_rearmed |
| PSP | PSP | ppsspp |
| NDS | NDS | melonds |
| N64 | N64 | mupen64plus_next |
| 街机 | FBNEO | fbneo |
| MAME | MAME | mame2010 |
| NeoGeo | NEOGEO | fbneo |
| PCE | PCE | mednafen_pce_fast |
| PCE CD | PCECD | mednafen_pce |
| Dreamcast | DREAMCAST | flycast |
| Naomi | NAOMI | flycast |
| Atomiswave | ATOMISWAVE | flycast |
| Saturn | SATURN | yabasanshiro |
| MSX | MSX | bluemsx |
| WonderSwan | WS | mednafen_wswan |
| Game Gear | GG | gearsystem |
| Master System | SMS | gearsystem |
| 32X | SEGA32X | picodrive |
| Atari 2600 | A2600 | stella |
| Atari 7800 | A7800 | prosystem |
| Atari 800 | A800 | atari800 |
| Atari ST | ATARIST | hatari |
| Amiga | AMIGA | puae |
| C64 | C64 | vice_x64 |
| DOS | DOS | dosbox_pure |
| Lynx | LYNX | handy |
| Virtual Boy | VB | mednafen_vb |
| VIC-20 | VIC20 | vice_xvic |
| Game & Watch | GW | gw |
| NGP | NGP | mednafen_ngp |
| NeoGeo CD | NEOCD | neocd |
| PICO-8 | PICO | retro8 |
| ScummVM | SCUMMVM | scummvm |

## BIOS

PS1 / PCE CD / NDS / Dreamcast 等需要的 BIOS 已从原厂卡只读复制到：

```
/home/anbernic/.config/retroarch/system/
```

（552MB，383 个文件，RetroArch 默认从这里读取。）

## 其他

- 第二卡槽由 systemd mount unit + udev 规则自动挂载为 **只读**，设备不会写它。
- 存档/即时存档默认写在 `~/.config/retroarch/`（内置卡），不会写到原厂卡。
- 原厂卡的 `System Volume Information` 等目录不会被复制或修改。
