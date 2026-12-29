#!/usr/bin/env python3
"""Mouse fork: draws the mouse keys' layout (docs/mouse-layout.svg) and the fork's LED patterns
(docs/mouse-led-patterns.svg) in gen_layer_svg.py's style. The keys come from the ANSI default keymap
(stm32/boards/hhkb/default_keymap.h: the owner's keymap since claude.138), the rules and timings from
docs/vial.md and stm32/keys/mousekey_lock.inc.
Rerun after changing either. usage: gen_mouse_svg.py [out_dir]"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
out_dir = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "docs"

# ---- geometry (gen_layer_svg.py's ANSI layout): key widths per row, x offset of each row ----
ANSI_ROWS = [([1.0] * 15, 0.0),
             ([1.5] + [1.0] * 12 + [1.5], 0.0),
             ([1.75] + [1.0] * 11 + [2.25], 0.0),
             ([2.25] + [1.0] * 10 + [1.75, 1.0], 0.0),
             ([1.0, 1.5, 6.0, 1.5, 1.0], 1.5)]
KEYS = []  # (flat index, x, y, w)
for _y, (_widths, _x) in enumerate(ANSI_ROWS):
    for _w in _widths:
        KEYS.append((len(KEYS), _x, float(_y), _w))
        _x += _w

# Base layer labels (physical order); the Fn layer comes from the firmware's default keymap.
BASE = ["Esc", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "=", "\\", "`",
        "Tab", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "[", "]", "Delete",
        "Ctrl", "A", "S", "D", "F", "G", "H", "J", "K", "L", ";", "'", "Return",
        "Shift", "Z", "X", "C", "V", "B", "N", "M", ",", ".", "/", "Shift", "Fn",
        "Alt", "◇", "Space", "◇", "Globe"]
# Fn-layer keycode -> (label, group); ___ (transparent) falls through to the base layer
FN_KEYS = {
    "K_POWER": ("Power", "system"), "K_INS": ("Ins", "system"), "K_DEL": ("Del", "system"),
    "K_CAPS": ("Caps", "system"), "K_PSCR": ("PrtSc", "system"), "K_SLCK": ("ScrLk", "system"),
    "K_PAUS": ("Pause", "system"), "K_BSPC": ("Bksp", "system"), "K_PENT": ("Enter", "keypad"),
    "K_UP": ("↑", "nav"), "K_DOWN": ("↓", "nav"), "K_LEFT": ("←", "nav"), "K_RGHT": ("→", "nav"),
    "K_HOME": ("Home", "nav"), "K_END": ("End", "nav"), "K_PGUP": ("PgUp", "nav"), "K_PGDN": ("PgDn", "nav"),
    "K_VOLU": ("Vol+", "media"), "K_VOLD": ("Vol-", "media"), "K_MUTE": ("Mute", "media"),
    "K_EJCT": ("Eject", "media"),
    "K_MS_UP": ("Mouse\n↑", "cursor"), "K_MS_DOWN": ("Mouse\n↓", "cursor"), "K_MS_LEFT": ("Mouse\n←", "cursor"),
    "K_MS_RIGHT": ("Mouse\n→", "cursor"), "K_MS_WH_UP": ("Wheel\n↑", "wheel"), "K_MS_WH_DOWN": ("Wheel\n↓", "wheel"),
    "K_MS_WH_LEFT": ("Wheel\n←", "wheel"), "K_MS_WH_RIGHT": ("Wheel\n→", "wheel"),
    "K_MS_BTN1": ("Left\nclick", "button"), "K_MS_BTN2": ("Right\nclick", "button"),
    "K_MS_BTN3": ("Middle\nclick", "button"), "K_MS_BTN4": ("Back\n(btn 4)", "button"),
    "K_MS_BTN5": ("Fwd\n(btn 5)", "button"), "K_MS_ACCEL0": ("Slow\nspeed", "speed"),
    "K_MOUSE_LOCK_ON": ("Lock\non", "lock"), "K_MOUSE_LOCK_OFF": ("Lock\noff", "lock"),
    "K_KEY_TURBO": ("Key\nturbo", "turbo"), "K_MOUSE_JIGGLE": ("Jiggle", "turbo"),
}
FN_KEYS.update({f"K_F{i}": (f"F{i}", "fkey") for i in range(1, 13)})


def default_fn_layer():
    """The ANSI default keymap's layer 1 (stm32/boards/hhkb/default_keymap.h), as (label, group) or None."""
    src = (ROOT / "stm32/boards/hhkb/default_keymap.h").read_text().split("#ifdef HHKB_JIS", 1)[1]
    ansi = src.split("\n#else\n", 1)[1]
    block = re.search(r"^    \[HHKB\] = \{(.*?)\n    \}", ansi, re.S | re.M)[1]
    codes = re.findall(r"K_\w+|___", re.sub(r"//.*", "", block))
    return [None if c == "___" else FN_KEYS[c] for c in codes]


FN_LAYER = default_fn_layer()
assert len(BASE) == len(KEYS) == len(FN_LAYER) == 60

GROUPS = {  # fill, text, legend
    "cursor": ("#cfe0f5", "#173a63", "Cursor"), "wheel": ("#d3f0ec", "#14524a", "Wheel"),
    "button": ("#f8d4e4", "#6e1f45", "Buttons"), "speed": ("#f8e4c4", "#6b4510", "Speed"),
    "lock": ("#e8891c", "#ffffff", "Mouse lock"), "turbo": ("#e3d9f3", "#3d2766", "Turbo / jiggle"),
    "nav": ("#e4ecf7", "#173a63", "Navigation"), "fkey": ("#dde3ea", "#2b3640", "F-keys"),
    "media": ("#cfe8d4", "#1d4d2a", "Media"), "system": ("#ece4d4", "#4a3c22", "System / editing"),
    "keypad": ("#ece4d4", "#4a3c22", "Keypad"), "mod": ("#ece4d4", "#4a3c22", "Modifier"),
    "exit": ("#444444", "#ffffff", "Lock control"), "globe": ("#2f6fd6", "#ffffff", "Globe"),
}
MODS = {29, 42, 53, 55, 56, 58}  # Ctrl, Shifts, Alt, ◇ (Command on a Mac)

U, PAD, LH = 44, 2, 56  # px per key unit, key gap, panel title height
LINE = 17
W = int(15 * U) + 40
svg = []


def save(name, height):
    head = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{height}" '
            'font-family="Helvetica, Arial, sans-serif">', '<rect width="100%" height="100%" fill="#ffffff"/>']
    (out_dir / name).write_text("\n".join(head + svg + ["</svg>"]) + "\n")
    print(f"wrote {out_dir / name}")
    svg.clear()


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;")


def text(x, y, s, size=12, ink="#555", bold=False):
    weight = ' font-weight="bold"' if bold else ""
    svg.append(f'<text x="{x}" y="{y}" font-size="{size}"{weight} fill="{ink}">{esc(s)}</text>')


def wrap(s, chars):
    lines, cur = [], ""
    for word in s.split():
        if cur and len(cur) + 1 + len(word) > chars:
            lines.append(cur)
            cur = word
        else:
            cur = f"{cur} {word}".strip()
    return lines + [cur]


def key(idx, x, y0, w, oy, lab, fill, ink):
    px, py = 20 + x * U + PAD, oy + LH + y0 * U + PAD
    svg.append(f'<rect x="{px:.1f}" y="{py:.1f}" width="{w * U - 2 * PAD:.1f}" height="{U - 2 * PAD:.1f}" '
               f'rx="4" fill="{fill}" stroke="#c8c8c8"/>')
    lines = lab.split("\n")
    longest = max(len(t) for t in lines)
    fs = 12 if longest <= 6 else 10 if longest <= 8 else 9
    for i, t in enumerate(lines):
        ty = py + (U - 2 * PAD) / 2 + 4 + (i - (len(lines) - 1) / 2) * (fs + 2)
        svg.append(f'<text x="{px + (w * U - 2 * PAD) / 2:.1f}" y="{ty:.1f}" '
                   f'font-size="{fs}" text-anchor="middle" fill="{ink}">{esc(t)}</text>')


def legend(y, groups):
    lx = 20
    for g in groups:
        fill, _, name = GROUPS[g]
        if lx + 34 + 7 * len(name) > W - 10:  # next line
            lx, y = 20, y + 22
        svg.append(f'<rect x="{lx}" y="{y}" width="14" height="14" rx="3" fill="{fill}" stroke="#c8c8c8"/>')
        text(lx + 20, y + 11, name, ink="#222")
        lx += 34 + 7 * len(name)
    return y + 26


def notes(y, lines):
    for line in lines:
        for part in wrap(line, 105):
            text(20, y + 11, part)
            y += LINE
    return y + 4


def fn_panel(oy):
    text(20, oy + 28, "Fn layer with the mouse keys (the default keymap; Vial can change it)",
         size=15, ink="#222", bold=True)
    for idx, x, y0, w in KEYS:
        entry = FN_LAYER[idx]
        if BASE[idx] == "Fn":
            key(idx, x, y0, w, oy, "Fn", "#444", "#fff")
        elif entry is None:
            key(idx, x, y0, w, oy, BASE[idx], "#fafafa", "#bbb")
        else:
            fill, ink, _ = GROUPS[entry[1]]
            key(idx, x, y0, w, oy, entry[0], fill, ink)
    y = legend(oy + LH + 5 * U + 10, ["cursor", "wheel", "button", "speed", "lock", "turbo", "nav", "media"])
    return notes(y, [
        "Mouse keys work with Fn held, over USB and Bluetooth. Slow speed (Fn + A) toggles a slower cursor, wheel, "
        "auto click and turbo; it is standard again at start-up and when the host is lost or switched.",
        "Jiggle (Fn + ]): after 30 s without input it nudges the cursor 1 right and back; any key but Fn turns it off. "
        "Key turbo (Fn + Y): the next key pressed repeats at 28 per second (slow: 12); Esc stops it.",
        "Globe (right Alt, Mac mode only; right Alt in Win and HHK mode): a tap does what macOS's Globe key does; "
        "held, the Fn layer's arrows ([ ; ' /) work without Fn.",
        "Hold repeat: an arrow, Page Up, Page Down, Backspace or Delete held for 250 ms repeats at 28 per second, "
        "at the standard speed only (Fn + A switches it off), and not with Cmd, Ctrl, Option or Globe held. "
        "Space too, tapped and then held again at once.",
        "Layers 2 and 3 (System 2) hold the same keys."])


def lock_panel(oy):
    text(20, oy + 28, "Mouse lock: Fn + G (Lock on) until Esc, Fn + B or B (Lock off); no Fn needed",
         size=15, ink="#222", bold=True)
    for idx, x, y0, w in KEYS:
        entry, base = FN_LAYER[idx], BASE[idx]
        if base == "Space":
            lab, g = "Left click", "button"
        elif base == "Esc":
            lab, g = "Esc\nunlock", "exit"
        elif base == "Delete":
            lab, g = "Delete\nend latch", "exit"
        elif base == "Fn":
            lab, g = "Fn: latch\n2× speed", "exit"
        elif base == "Globe":
            lab, g = "Globe", "globe"
        elif idx in MODS:
            lab, g = base, "mod"
        elif base in ("Tab", "Return"):
            lab, g = base, "nav"
        elif entry and entry[1] in ("cursor", "wheel", "button", "speed", "lock", "nav") or \
                entry and entry[0] == "Jiggle":
            lab, g = entry
            if entry[0] == "Jiggle":
                g = "turbo"
        else:
            key(idx, x, y0, w, oy, base, "#fafafa", "#ccc")
            continue
        fill, ink, _ = GROUPS[g]
        key(idx, x, y0, w, oy, lab, fill, ink)
    y = legend(oy + LH + 5 * U + 10, ["cursor", "wheel", "button", "speed", "lock", "nav", "mod", "exit"])
    return notes(y, [
        "Grey keys do nothing (orange while held). The Fn + Ctrl chords still work. While Cmd, Ctrl, Option or "
        "Globe is held (not Shift) the lock steps aside, so shortcuts such as Cmd + W or Cmd + click work.",
        "Fn held moves the cursor and wheel at twice the speed. Latch (drag): hold Fn and press a button (or Space); "
        "it stays down after release. That button again lets go; Esc or Lock off lets go and unlocks.",
        "Auto click: while latched, Fn + the same button again within 1 s clicks it 28 times a second (slow: 12). "
        "Delete ends a latch or auto click and stays locked.",
        "The lock ends by itself after 15 min without a key press, when the host is lost or switched, and at power-off."])


y = fn_panel(0)
y = lock_panel(y + 6)
save("mouse-layout.svg", y + 10)

# ---- LED patterns of the mouse fork: (title, detail, [(start ms, end ms, colour)]) ----
BLUE, ORANGE = "#2f6fd6", "#e8891c"
SPAN = 3000


def blinks(n, half, colour, start=0):
    return [(start + 2 * i * half, start + (2 * i + 1) * half, colour) for i in range(n)]


def ticks(period, lit, colour, end=SPAN):
    return [(t, t + lit, colour) for t in range(0, end, period)]


ROWS = [
    ("Mouse lock", [
        ("Locked", "Lock on: orange 500 ms, 500 ms dark, then one 100 ms flash every 1.5 s",
         [(0, 500, ORANGE)] + blinks(1, 100, ORANGE, 1000) + blinks(1, 100, ORANGE, 2500)),
        ("Locked, slow speed", "As locked, but two flashes every 1.5 s",
         [(0, 500, ORANGE)] + blinks(2, 100, ORANGE, 1000) + blinks(2, 100, ORANGE, 2500)),
        ("Button latched", "One 300 ms flash every second (slow or not)", ticks(1000, 300, ORANGE)),
        ("Auto click", "Orange for the first 10 ms of each click (28 a second; slow: 12), nothing else",
         ticks(36, 10, ORANGE)),
        ("Key that does nothing", "Orange while it is held, then 1 s without the periodic flash",
         [(0, 400, ORANGE)] + blinks(1, 100, ORANGE, 1400)),
        ("Unlocked", "Esc, Lock off or 15 min idle: blue 500 ms (Lock off while unlocked shows it too)",
         [(0, 500, BLUE)]),
        ("Latch or auto click ended", "Delete while latched or clicking: two blue flashes, stays locked",
         blinks(2, 100, BLUE)),
        ("Speed shown", "Fn + A outside the lock, or Lock on while locked: one flash standard, two slow (slow shown)",
         blinks(2, 100, BLUE)),
    ]),
    ("Key turbo and jiggle", [
        ("Turbo armed", "After the turbo key: orange 100 ms on, 100 ms off until a key is chosen",
         blinks(15, 100, ORANGE)),
        ("Turbo repeating", "Orange for the first 10 ms of each press (28 a second; slow: 12)", ticks(36, 10, ORANGE)),
        ("Turbo stopped", "Esc, or 10 s armed with no key: two blue flashes", blinks(2, 100, BLUE)),
        ("Jiggle on, each jiggle", "Blue, orange, blue, 100 ms each (only jiggle uses this pattern)",
         [(0, 100, BLUE), (100, 200, ORANGE), (200, 300, BLUE)]),
        ("Jiggle off", "Any key but Fn: two blue flashes (one at 5 % battery)", blinks(2, 100, BLUE)),
    ]),
    ("Other fork signals", [
        ("Start-up over Bluetooth", "On batteries (also after USB is unplugged) or with Bluetooth selected: blue blinks "
         "the slot number (slot 2 shown); over USB blue is on 1 s", blinks(2, 300, BLUE)),
        ("Bluetooth slot 5-8", "Selected, at start-up, or a light press of the switch: orange once, then blue 1-4 times "
         "(slot 7 shown)", [(0, 300, ORANGE)] + [(600 + 600 * i, 900 + 600 * i, BLUE) for i in range(3)]),
        ("Globe held", "Blue stays on while Globe is held (Mac mode)", [(0, 2000, BLUE)]),
        ("Host lost", "USB unplugged or asleep, or Bluetooth disconnected: two blue flashes; lock, jiggle and "
         "turbo end", blinks(2, 100, BLUE)),
        ("Updates allowed", "Fn + Ctrl + U: firmware updates may start for 5 minutes, over USB too", blinks(2, 300, ORANGE)),
        ("Power-off", "Orange 1 s at every power-off: switch held 2 s, 4 h after the last key, or 15 min without "
         "a Bluetooth link (on batteries, SW6 OFF)", [(0, 1000, ORANGE)]),
    ]),
]
TX, TW = 470, 200
text(20, 28, "LED Patterns: mouse fork (the Hybrid shows one colour at a time)", size=17, ink="#222", bold=True)
text(20, 48, "The stock patterns (pairing, batteries, updates): docs/led-patterns.svg", size=11)
y = 58
for name, rows in ROWS:
    y += 14
    text(20, y + 12, name, size=14, ink="#222", bold=True)
    for t in range(0, SPAN + 1, 1000):
        text(TX + TW * t / SPAN - 6, y + 12, f"{t // 1000} s", size=10, ink="#888")
    y += 22
    for i, (title, detail, spans) in enumerate(rows):
        h = 40 + 13 * (len(wrap(detail, 70)) - 1)
        if i % 2 == 0:
            svg.append(f'<rect x="14" y="{y}" width="{W - 28}" height="{h}" rx="3" fill="#f4f6f8"/>')
        text(20, y + 17, title, ink="#222", bold=True)
        for k, line in enumerate(wrap(detail, 70)):
            text(20, y + 32 + 13 * k, line, size=11)
        svg.append(f'<rect x="{TX}" y="{y + 18}" width="{TW}" height="4" rx="2" fill="#dde1e6"/>')
        for a, b, colour in spans:
            wpx = max(TW * (b - a) / SPAN, 0.8)
            svg.append(f'<rect x="{TX + TW * a / SPAN:.1f}" y="{y + 12}" width="{wpx:.1f}" '
                       f'height="16" rx="{1 if wpx < 4 else 3}" fill="{colour}"/>')
        y += h
save("mouse-led-patterns.svg", y + 14)
