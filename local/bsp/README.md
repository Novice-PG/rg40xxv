# Local BSP: USB-C rescue console

This directory is **not** part of the upstream Armbian board support. It adds a
serial console and a private network on the USB-C OTG port, so a fresh install
can still be reached when WiFi or the network setup is broken.

The board has no UART header and no keyboard, so this is the only recovery
channel besides removing the SD card.

## What it does

- `usb0`: point-to-point ethernet, `192.168.77.1/24` on the handheld. With a
  data cable the PC sees a new USB network interface and can `ssh
  root@192.168.77.1`.
- `ttyGS0`: a login prompt on `/dev/ttyACM0` on the PC.
- `mode=both` by default; `serial`, `net` and `off` are also accepted. `off`
  leaves the port free for USB host use. With an OTG adapter the port keeps
  working as a host regardless of the mode.

## Install into a build tree

The files mirror the layout of the board package:

```bash
BSP=config/optional/boards/anbernic-rg40xxv-ddr3/_packages/bsp-cli
mkdir -p "$BSP"
cp -a local/bsp/usr "$BSP/"
cp -a local/bsp/etc "$BSP/"
```

Then enable the service from the board config, inside
`post_family_tweaks__anbernic_rg40xxv_ddr3_extras()` (the same file that
symlinks `rg40xxv-audio.service` and `rg40xxv-rgb.service`):

```bash
	ln -sf /etc/systemd/system/rg40xxv-usb-gadget.service \
		"${SDCARD}/etc/systemd/system/multi-user.target.wants/rg40xxv-usb-gadget.service"
```

The console service is started by the gadget service, so only
`rg40xxv-usb-gadget.service` needs the symlink.

## Notes

- `rg40xxv-usb-console.service` starts its own `agetty` on `ttyGS0`; it does
  not reuse the serial console unit, so root autologin settings are not
  inherited.
- NetworkManager is told to leave `usb0` alone; the script assigns the address.
- The gadget needs a data cable. A charge-only cable shows nothing on the PC.
