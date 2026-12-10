#!/usr/bin/python3
"""Generate /etc/X11/app-defaults/XVkbd-rg40xxv for the RG40XX V OSK.

Layout follows the reference keyboard the user provided:
  row0  Esc F1..F12 Del
  row1  ` 1..0 - = Backspace
  row2  Tab Q..P [ ] \
  row3  CapsLock A..L ; ' Enter
  row4  Shift Z../            (single Shift - screen keyboard, not finger typed)
  row5  Ctrl Alt Win _space_ Alt Ctrl <- v ^ ->

Every key gets an explicit width so that, with xvkbd's fixed 2px inter-key
gap, each row tiles the full 641px usable width:  sum(w) = 641 - 2*n.
Without explicit widths xvkbd sizes keys from label metrics, rows end up
uneven and the Xaw Form stretches them past the 640px window (clipping).
"""

import os

TARGET_LEFT = 2      # first key starts at x=2
GAP = 2
USABLE = 641 - TARGET_LEFT   # 639 px from first key start to right edge


def emit_widths(rows):
    """rows: list of list of (name_for_resource, width) -> resource lines."""
    out = []
    for keys in rows:
        total = sum(w for _, w in keys)
        for name, w in keys:
            out.append("xvkbd*%s.width: %d" % (name, w))
        out.append("! row total %d (target %d)" % (total, target(len(keys))))
    return out


def target(n):
    return USABLE - GAP * (n - 1)


# ---------------------------------------------------------------- layout ----
keys_normal = [
    ["Escape", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10",
     "F11", "F12", "Delete"],
    ["`", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "=", "BackSpace"],
    ["Tab", "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "[", "]", "\\"],
    ["Caps_Lock", "a", "s", "d", "f", "g", "h", "j", "k", "l", ";", "'", "Return"],
    ["Shift_L", "z", "x", "c", "v", "b", "n", "m", ",", ".", "/", "Shift_R"],
    ["Control_L", "Alt_L", "Super_L", "space", "Alt_R", "Control_R",
     "Left", "Right", "Up", "Down"],
]

keys_shift = [
    ["Escape", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10",
     "F11", "F12", "Delete"],
    ["~", "!", "@", "#", "$", "%", "^", "&", "*", "(", ")", "_", "+", "BackSpace"],
    ["ISO_Left_Tab", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "{", "}", "|"],
    ["Caps_Lock", "A", "S", "D", "F", "G", "H", "J", "K", "L", ":", "\"", "Return"],
    ["Shift_L", "Z", "X", "C", "V", "B", "N", "M", "<", ">", "?", "Shift_R"],
    ["Control_L", "Alt_L", "Super_L", "space", "Alt_R", "Control_R",
     "Left", "Right", "Up", "Down"],
]

# Non-modal labels: two lines (shifted char above base char), like a real keycap.
# Arrow labels MUST be lowercase left/right/up/down -> xvkbd draws bitmaps.
key_labels = [
    ["Esc", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10",
     "F11", "F12", "Del"],
    ["~\n`", "!\n1", "@\n2", "#\n3", "$\n4", "%\n5", "^\n6", "&\n7", "*\n8",
     "(\n9", ")\n0", "_\n-", "+\n=", "Backspace"],
    ["Tab", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "{\n[", "}\n]",
     "|\n\\"],
    ["Caps\nLock", "A", "S", "D", "F", "G", "H", "J", "K", "L", ":\n;",
     "\"\n'", "Return"],
    ["Shift", "Z", "X", "C", "V", "B", "N", "M", "<\n,", ">\n.", "?\n/", "Shift"],
    ["Ctrl", "Alt", "Win", "space", "Alt", "Ctrl", "left", "right", "up", "down"],
]

# --------------------------------------------------------------- widths ----
# Row widths are solved from a device-measured model, not guessed:
#   end ~= 2 + 2*(n-1) + 2*sum_measured - sum_requested
# where sum_measured depends ONLY on the keycap labels (Xaw refuses to shrink a
# key below its label) and is independent of what we request.  So a row that is
# too wide has to have its requested sum INCREASED - shrinking it just turns the
# freed space into extra inter-key gap.  Solved targets give end ~= 640.
# row0: Esc | F1..F9 | F10..F12 | Del          (sum_requested 613 -> end 640)
row0 = [("Escape", 48)]
row0 += [("F%d" % i, 42) for i in range(1, 10)]
row0 += [("F10", 46), ("F11", 46), ("F12", 46)]
row0 += [("Delete", 49)]

# row1: ` | digits | - | = | Backspace         (605 -> 610, end 646 -> ~640)
row1 = [("1,0", 45)]
row1 += [("1,%d" % i, 41) for i in range(1, 11)]
row1 += [("1,11", 42), ("1,12", 42), ("BackSpace", 71)]

# row2: Tab | qwertyuiop | [ ] \               (613 -> end 640)
row2 = [("Tab", 52)]
row2 += [("2,%d" % i, 42) for i in range(1, 11)]
row2 += [("2,11", 47), ("2,12", 47), ("2,13", 47)]

# row3: CapsLock | asdfghjkl | ; ' | Return    (600 -> 612, end 652 -> ~640)
row3 = [("Caps_Lock", 64)]
row3 += [("3,%d" % i, 45) for i in range(1, 10)]
row3 += [("3,10", 45), ("3,11", 45), ("Return", 53)]

# row4: Shift | zxcvbnm | , . / | Shift_R      (601 -> 614, end 653 -> ~640)
row4 = [("Shift_L", 80)]
row4 += [("4,%d" % i, 47) for i in range(1, 8)]
row4 += [("4,8", 47), ("4,9", 47), ("4,10", 47)]
row4 += [("Shift_R", 64)]

# row5: Ctrl Alt Win space Alt Ctrl | arrows   (609 -> 618, end 650 -> ~640)
row5 = [("Control_L", 60), ("Alt_L", 52), ("Super_L", 54), ("space", 148),
        ("Alt_R", 52), ("Control_R", 60),
        ("Left", 48), ("Right", 48), ("Up", 48), ("Down", 48)]

width_rows = [row0, row1, row2, row3, row4, row5]

# ------------------------------------------------------------------ emit ----
def spec(rows):
    # Two distinct newline problems, both solved here:
    #  1) Row separator: a plain "\<newline>" is dropped entirely by Xrm, so
    #     RedefineKeys never sees a row advance (all keys land in row 0 and
    #     NUM_KEY_COLS=25 silently truncates the rest).  Emit the C escape
    #     "\n" followed by the continuation backslash - the shipped
    #     XVkbd-small.ad style ("... Del \n\").
    #  2) Two-line keycap labels: the Python source writes them as real
    #     newline characters.  A raw newline in a value TERMINATES the value,
    #     so everything after the first label is lost.  Escape them back to
    #     the two-character sequence "\n", which Xrm converts to a newline
    #     only where we want one.
    def tok(t):
        # backslashes FIRST: a lone '\' in a value escapes the following space
        # and the token silently disappears (that is how the "\" key vanished
        # from row 2), so every literal backslash must be doubled.
        return t.replace("\\", "\\\\").replace("\n", "\\n")

    return " \\n\\\n  ".join(" ".join(tok(t) for t in r) for r in rows)


lines = []
lines.append("!! XVkbd-rg40xxv.ad - Anbernic RG40XX V on-screen keyboard")
lines.append("!! 640x480: 6 rows, standard PC key positions, no keypad, no gaps.")
lines.append("!! Generated by userpatches/rg40xxv/gen_xvkbd_layout.py")
lines.append("")
lines.append("xvkbd.NormalKeys: \\")
lines.append("  " + spec(keys_normal))
lines.append("")
lines.append("xvkbd.ShiftKeys: \\")
lines.append("  " + spec(keys_shift))
lines.append("")
lines.append("xvkbd.KeyLabels: \\")
lines.append("  " + spec(key_labels))
lines.append("")
lines.append("!! no auto-repeat: makes every key an Xaw Command (stable width)")
lines.append("xvkbd.autoRepeat: false")
lines.append("")
lines.append("!! no completion echo bar.  xvkbd integrates a completion panel into")
lines.append("!! the main form; it renders as a white strip that sits at the SAME")
lines.append("!! y as row0 and paints over Esc/F1..F12 (only Del stuck out), and")
lines.append("!! it grows as you type - measured on hardware 583x16.  The")
lines.append("!! instance name is camelCase: the underscore spelling")
lines.append("!! (integrate_completion_panel) is an unknown resource and Xt")
lines.append("!! silently ignores it, which is why the strip survived the first")
lines.append("!! attempt to disable it.")
lines.append("xvkbd*integrateCompletionPanel: false")
lines.append("")
lines.append("!! zero inter-key gap: keys tile the row instead of Xaw Form spreading")
lines.append("!! them (spreading is what pushed rows past the 640px screen edge)")
lines.append("!! defaultDistance = the form's own default; horizDistance = the")
lines.append("!! per-child constraint actually used by Xaw when chaining fromHoriz")
lines.append("xvkbd*form.defaultDistance: 0")
lines.append("xvkbd*Form.defaultDistance: 0")
lines.append("xvkbd*defaultDistance: 0")
lines.append("xvkbd*horizDistance: 0")
lines.append("xvkbd*HorizDistance: 0")
lines.append("")
lines.append("!! look: light letter keys, darker modifier keys")
lines.append("xvkbd.GeneralBackground: #ececec")
lines.append("xvkbd.SpecialBackground: #c4c4c4")
lines.append("xvkbd.FocusBackground: #ffd75e")
lines.append("xvkbd*foreground: #101010")
lines.append("")
lines.append("!! explicit key widths; geometry is validated on-device, because Xaw")
lines.append("!! rounds each key by +/-1px (measured sum = requested sum - 0..11).")
bad = False
for i, keys in enumerate(width_rows):
    n = len(keys)
    if n != len(keys_normal[i]) or n != len(key_labels[i]):
        print("!! row %d length mismatch: keys=%d normal=%d labels=%d"
              % (i, n, len(keys_normal[i]), len(key_labels[i])))
        bad = True
    total = sum(w for _, w in keys)
    lines.append("!! row%d n=%d sum=%d" % (i, n, total))
    for name, w in keys:
        lines.append("xvkbd*%s.width: %d" % (name, w))
    lines.append("")

text = "\n".join(lines).rstrip() + "\n"
# Write next to this script, not to a hard-coded checkout path: the old
# The old absolute build path no longer exists after the repo moved,
# so running the generator silently failed (or
# wrote into a stale tree) instead of refreshing the shipped app-defaults.
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                   "XVkbd-rg40xxv")
with open(OUT, "w") as f:
    f.write(text)
print("written; layout errors:", bad)
