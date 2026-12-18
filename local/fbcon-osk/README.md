# rg40xxv-osk

English on-screen keyboard for the RG40XX V fbcon (640x480, 32bpp).
It draws directly on `/dev/fb0`, reads the H700 gamepad and volume keys,
and injects key events through `/dev/uinput`. The console cursor is hidden
while the keyboard is shown and restored when it closes. The keyboard repaints
itself if console output (for example a full-screen app) overwrites it.
While the keyboard is open the console is temporarily resized to the 18 rows
above it (`TIOCSWINSZ`), so full-screen apps such as `htop`/`btop` relayout to
fit and do not lose their first lines. Closing the keyboard restores the
original 30-row console; full-screen apps redraw on `SIGWINCH`, while an
unchanged shell screen is restored exactly.

## Controls (keyboard visible)

| Input | Function |
| --- | --- |
| D-pad | move key selection (default) |
| Left stick | arrow keys, history/line editing (default) |
| L3 (left stick click) | swap D-pad and left-stick roles |
| A | type selected key |
| B | Backspace |
| X | Tab |
| Y | Space |
| Start | Enter |
| Select | sticky Ctrl (one shot) |
| L1 | Shift (double tap = Caps lock) |
| R1 | SYM layer toggle |
| L2 | Esc |
| R2 | Delete (forward delete) |
| Volume+ / Volume- | adjust ALSA mixer volume |
| Menu | show/hide keyboard |

When the keyboard is hidden, D-pad/left stick still send arrow keys in the
current role (default: left stick) and Menu shows the keyboard. L3 swaps the
roles in either state. Pressing L3 resets to the default role on reboot.

`rg40xxv-volume` is called by the OSK for the volume keys; it adjusts the
first usable `Line Out` / `DAC` / etc. mixer control on card 0, with a 250 ms
debounce.

## Service

`rg40xxv-osk.service` runs the daemon at boot:

```
systemctl status rg40xxv-osk
```

The whole feature can be turned off (root only). When the service is stopped
it holds no `EVIOCGRAB`, so every gamepad and volume button returns to its
stock kernel/console behaviour:

```
rg40xxv-osk-ctl status     # show autostart and running state
rg40xxv-osk-ctl off        # stop now + disable autostart
rg40xxv-osk-ctl on         # enable autostart + start now
rg40xxv-osk-ctl start      # start now, keep autostart as-is
rg40xxv-osk-ctl stop       # stop now, keep autostart as-is
rg40xxv-osk-ctl restart
```

`on`/`off` are aliases for `enable`/`disable`:

```
systemctl enable --now rg40xxv-osk     # autostart at boot
systemctl disable --now rg40xxv-osk    # default off at boot, stop now
```

## Files

- `/usr/local/bin/rg40xxv-osk` — daemon binary
- `/usr/local/bin/rg40xxv-osk-ctl` — root-only service control helper
- `/usr/local/bin/rg40xxv-volume` — ALSA mixer helper for volume keys
- `/usr/lib/systemd/system/rg40xxv-osk.service`
- `/usr/local/share/rg40xxv-osk/` — source (`osk.c`, `font8x8.h`) and this file
