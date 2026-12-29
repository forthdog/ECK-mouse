<p align="center"><img src="docs/logo.svg" alt="ECK logo: three lavender keycaps" width="304"></p>

# ECK

Open firmware for electrostatic-capacitive (Topre) keyboards built on the STM32L072. It runs on the keyboard's own controller and installs over USB: no soldering, no hardware changes.

**ECK-mouse** is a fork of [ECK](https://github.com/jlpoltrack/ECK) with mouse keys, a mouse lock, key turbo, jiggle and eight Bluetooth slots for the ANSI Hybrid, used on an HHKB Professional Hybrid Type-S, white (`PD-KB800WS`): [what it adds, its key layout and LED patterns](#this-fork-mouse-keys). Its keyboard firmware updates over USB only ([why](#bluetooth-updates-in-this-fork)).

## Supported keyboards

| Keyboard | Status | Install |
| --- | --- | --- |
| HHKB Professional Hybrid and Hybrid Type-S (`PD-KB800…`) | **Tested** on `PD-KB800BS`, USB and Bluetooth | [Web flasher](#web-flasher) or release `.hfb` |
| HHKB Professional Classic | Builds; untested on hardware | Web flasher or release `.hfb` |
| HHKB Professional Classic Type-S | Builds; untested on hardware | Web flasher or release `.hfb` |
| HHKB Professional Hybrid JIS and Hybrid Type-S JIS (`PD-KB820…`) | **Tested** by a user on `PD-KB820WS`, USB and Bluetooth ([#2](https://github.com/jlpoltrack/ECK/issues/2)) | Web flasher or release `.hfb` ([JIS](docs/models.md#jis)) |
| HHKB Professional Classic Type-S JIS | Builds; untested on hardware | Web flasher or release `.hfb` ([JIS](docs/models.md#jis)) |
| Topre Realforce R3S US TKL (`R3SD13`) | **Tested**, USB | Web flasher or release `.rfb` |

Model numbers, what isn't supported (HHKB Pro 2, Studio) and why: [docs/models.md](docs/models.md).

## Features

- **Key sensing:** 1000 Hz scanning over USB (stock HHKB: ~50 Hz), factory thresholds or per-key calibration, adjustable actuation point and hysteresis, Rapid Trigger.
- **[Vial](docs/vial.md)** on every keyboard, no definition file needed: keymap, macros, tap dance, combos, key overrides, Caps Word, one-shot keys, QMK settings.
- **[VIA](docs/via.md)** with the **HHKB Settings** menu (tap-hold, calibration, Rapid Trigger, LEDs): press Fn + Ctrl + V to switch to VIA mode until the next restart.
- Mod-Tap and Layer-Tap, two base/Fn layer pairs, assignable LEDs, stock DIP switch behaviour on the HHKB.
- **Hybrid:** Bluetooth LE with eight host slots (upstream four) on Nordic's S132 SoftDevice ([`nrf52/`](nrf52/README.md)), the stock key combinations, VIA and Vial over Bluetooth ([VIA](docs/via.md)), firmware updates over Bluetooth for the nRF52 only in this fork ([why](#bluetooth-updates-in-this-fork)), and much lower battery drain ([below](#hybrid-battery-life)).

Full feature list and day-to-day use: [docs/overview.md](docs/overview.md). Open work: [docs/deferred.md](docs/deferred.md).

## Install

### Web flasher

**<https://forthdog.github.io/ECK-mouse/>** (Chrome or Edge on a desktop, for WebHID and WebUSB). It carries the latest release, with one tab for the HHKB and one for the Realforce R3S. Click **Connect keyboard** and it offers what fits your keyboard: first install from stock (on the Hybrid, followed by ECK's boot stub, which enables USB updates and recovery), updates and settings backup on the Hybrid and the R3S, the SW6 reinstall steps on a Classic, and recovery for a Hybrid or R3S that doesn't start. On the R3S, an update with Topre's own `.rfb` (Advanced) puts the stock firmware back.

Tested on a Hybrid running ECK: keyboard and Bluetooth updates (over USB, and both over Bluetooth in Chrome on a Mac), settings backup and restore, both recovery buttons. First install from stock firmware is not yet tested on an HHKB. On the R3S, the flasher's code passed install from stock, update, backup, restore and the return to stock on the owner's keyboard (driven from Node by `tools/web_bench/bench.mjs`); its buttons haven't been clicked through in Chrome with an R3S yet.

> On Windows, ST's DFU loader needs the WinUSB driver once (Zadig, device "DFU in FS Mode").

Command-line alternatives: [Hybrid updates](docs/hybrid-update.md), [Classic install](docs/install.md), [backup and restore](docs/backup-restore.md).

### Realforce R3S

Use the web flasher's Realforce R3S tab or a release `.rfb`, or build it (see [Build](#build-test-flash)) and flash over USB; either works from Topre's stock firmware, from ECK, or from ST's DFU loader:

```bash
./build.sh r3s
uv run -q --with hidapi python3 tools/r3s/r3s_backup.py flash build/r3s/eck_r3s.rfb
```

Chords (hold Fn + Ctrl): **W** switches Mac mode (Alt and Win swap on both sides, until unplugged; Simple Mode blinks blue twice for Mac, once for Win), **V** VIA mode (twice into VIA, once back to Vial). Num, Caps and Scroll Lock light as the computer reports them (macOS reports only Caps Lock). During a firmware update Simple Mode stays magenta.

The R3S has no recovery switch: hold Esc and Caps Lock while plugging it in and it starts ST's DFU loader (Simple Mode lit magenta), and the web flasher (Recover firmware) or `r3s_backup.py` can flash or restore from there (including Topre's stock `.rfb`). Hardware notes and measurements: [docs/r3s-hardware.md](docs/r3s-hardware.md).

## Hybrid battery life

Stock firmware is either on (5.1 mA idle on batteries) or off. On batteries, ECK steps down instead:

| State | When | Battery current | Wake |
| --- | --- | --- | --- |
| Active | In use | 4.3 mA | |
| Idle | 5 s without a key (Bluetooth) | 1.50 mA | Any key |
| Deep sleep | 60 min without a key (SW6 OFF), 10 min pairing, 1 min without reaching the host | 0.33 mA | Any key (not typed), switch or USB |
| Off | Power switch held 2 s; mouse fork (SW6 OFF): also 4 h after the last key press, or 15 min without a Bluetooth link, on batteries (`PWR_FULL_OFF_MS`, `PWR_UNLINKED_OFF_MS`); orange 1 s at every power-off | 0.20 mA (stock 0.20 mA) | Switch held 1 s, or USB |

A day of 2 h typing, 6 h idle and 16 h asleep comes to roughly 2-3 months on two AA cells (estimate). Details: [overview](docs/overview.md#hybrid-use), [measurements](docs/hybrid-hardware.md#5-power).

## Build, test, flash

Needs the Arm GNU Toolchain 15.3.Rel2 (`arm-none-eabi-gcc`; CI uses the same), CMake, `uv`, and for the Hybrid `.hfb` the nRF5 SDK 17.1.1, found through `$NRF5_SDK_ROOT`, `../../SDKs/nRF5_SDK_17.1.1` or `../nRF5_SDK_17.1.1`.

```bash
./build.sh hybrid    # build/hybrid/eck_hybrid.bin and .hfb; also classic, type_s, hybrid_jis, type_s_jis, r3s
tests/run_all_tests.sh
uv run --with hidapi python3 tools/hybrid_update.py stm32 build/hybrid/eck_hybrid.bin
```

Options, CI and releases: [docs/build.md](docs/build.md).

## Layout

| Path | Contents |
| --- | --- |
| `stm32/app/` | Startup, keyboard task, FreeRTOS config |
| `stm32/keys/` | Layers, hold-tap, one-shot, macros |
| `stm32/via/` | Vial and VIA protocols, HHKB Settings menu, keymap/macro storage, HHKB `via.json` |
| `stm32/usb/` | USB HID (TinyUSB glue, descriptors) |
| `stm32/platform/` | Shared firmware config, clocks, LEDs, EEPROM writer, linker script, FreeRTOS port |
| `stm32/boards/hhkb/` | HHKB board: matrix, layout and EEPROM map (`board_config.h`), default keymap, matrix scan, DIP switches |
| `stm32/boards/r3s/` | Realforce R3S board: matrix, layout, EEPROM map, scan, indicators, `via.json` |
| `stm32/ec/` | Scan timing, calibration, Rapid Trigger |
| `stm32/hybrid/` | Hybrid power, sleep, Bluetooth chords, SPI link to the nRF52 |
| `stm32/boot/` | Hybrid Bank 1 boot stub |
| `stm32/vendor/` | FreeRTOS 11.3.3, TinyUSB 0.21.0 subset, ST CMSIS and LL headers |
| `common/` | `ble_link.h`, shared by the STM32 and nRF52 builds |
| `nrf52/` | nRF52832 Bluetooth app (nRF5 SDK 17.1.1) |
| `tools/` | `.hfb` builder, flashers, Hybrid updater, build hash check, web bundler; `tools/bench/` (bench measurements), `tools/r3s/` (R3S flasher and analysis) |
| `web/` | Web flasher |
| `tests/` | Host unit tests (C and Python) |

Mouse fork: its own code sits in `*_fork.inc` / `*_fork.h` files beside the upstream files they extend (and in `stm32/keys/mousekey.c`, `turbo.c`, `repeat.c`); upstream files only carry the `#include` and hook calls, marked `mouse fork`, so upstream merges touch few lines.

## This fork: mouse keys

This firmware is ECK with a mouse fork for the ANSI Hybrid: mouse keys, the mouse lock (with latch and auto click), mouse jiggle, key turbo, hold repeat (arrows, Page Up / Down, Backspace, Delete, and Space tapped then held), a Globe key, eight Bluetooth slots and a choice of chord key. The fork's owner uses it on an **HHKB Professional Hybrid Type-S, white, ANSI (`PD-KB800WS`)**; every ANSI Hybrid runs the same `hybrid` build ([models](docs/models.md)). The default keymap (from claude.138) holds the mouse keys: Space is SpaceFn (tap Space, hold Fn), right Alt is Globe (right Alt outside Mac mode), and the Fn layer has the mouse keys, Lock on/off, key turbo and jiggle, with volume and Eject on Z X C V. Vial can change any of them (Mouse keys and User tabs); a keyboard that already holds a keymap keeps it until Vial's reset. Every rule and timing: [Vial](docs/vial.md). The stock pictures still apply: [layers](docs/layers.svg), [DIP switches](docs/dip-switches.svg), [LED patterns](docs/led-patterns.svg) (JIS: [layers](docs/layers-jis.svg), [DIP switches](docs/dip-switches-jis.svg); R3S: [LEDs](docs/r3s-leds.svg)).

**Space (SpaceFn, `LT1(KC_SPC)` in Vial)** is a hold-tap key: a tap types Space, a hold is Fn (layer 1, the mouse keys). How it decides:

- **Released within the tapping term** (default 220 ms): Space, sent on release.
- **Held past the tapping term:** Fn, until Space is released; nothing is typed.
- **Another key goes down while Space is held** (Permissive hold, default on): Fn at once, even before the tapping term, so Space + J is Fn + J. Fast typing that overlaps Space with the next letter can turn that letter into its Fn-layer key; turn Permissive hold off, or shorten the tapping term, if that happens.
- **Tap, then press and hold again within the quick tap time** (default 150 ms; 0 disables): Space repeats as a held Space, and no Fn; from 250 ms on at 28 per second ([hold repeat](#hold-repeat), claude.151).

The three times are settings, not keymap entries: VIA mode's **HHKB Settings** (Fn + Ctrl + V; [VIA settings](docs/via.md#settings)) or Vial's **QMK Settings → Tap-Hold** (Tapping Term, Quick Tap Term, and Hold On Other Key Press, which is ECK's Permissive hold); they apply to every hold-tap key and are saved on the keyboard. In the mouse lock Space is no hold-tap: it is the left mouse button at once, held as long as Space is held (drag), and never Fn; use the Fn key for the lock's Fn uses (twice the speed, latch). Key turbo repeats Space, not Fn ([Vial](docs/vial.md)).

The default mouse keys and the mouse lock (`tools/gen_mouse_svg.py`):

<p align="center"><img src="docs/mouse-layout.svg" alt="Fn layer with the mouse keys, and the keys that work in the mouse lock" width="700"></p>

The fork's LED patterns:

<p align="center"><img src="docs/mouse-led-patterns.svg" alt="LED patterns of the mouse lock, auto click, key turbo, jiggle and power-off" width="700"></p>

**USB and Bluetooth IDs** are ECK's own on every board: `CAFE:4010` HHKB, `CAFE:4011` R3S, `CAFE:4012` JIS, over USB and in the nRF52's Bluetooth PnP ID. The tools find keyboards by product string (USB) or by the `CAFE` vendor ID (Bluetooth). Globe sends AC Next Keyboard Layout Select (`0x29D`), which macOS takes as its Globe key; macOS ignores Globe + arrow keys from it.

**Mac users:** with ECK's IDs macOS treats the keyboard as a third-party keyboard, so some Apple-keyboard behaviour (such as Globe + arrow keys) is missing. If you need it, you can look into using Apple's USB and Bluetooth vendor and product IDs yourself as a special case, in your own build and at your own risk; this fork doesn't ship them or give their values.

**Tested only on the owner's keyboard:** the mouse fork was developed and tested on one keyboard, the owner's `PD-KB800WS`, with a Mac, over USB and Bluetooth (up to claude.137). claude.138 was the first release with ECK's own IDs; claude.139's speed changes were tested on it in builds with other IDs (claude.137w5-w7), and the changes in claude.145 (hold repeat, the slow rate and the start-up LED) have run on it since as claude.140-144, also with other IDs. The changes in claude.147 (eight slots, the right Alt as chord key) run on it as claude.146, with other IDs too, and slots 1-8 all work, paired with different devices; claude.149's simpler slot LED code runs on it as claude.148, and claude.151's hold repeat for Space as claude.150. The release builds themselves, with ECK's IDs, have not been run on a keyboard. No other keyboard or model has run the fork; the **Tested** entries in the table at the top are upstream ECK's.

**Firmware updates need the chord** on the keyboard first (Fn + Ctrl + U, two orange blinks), over USB too: [updates](docs/hybrid-update.md#2-updating-eck).

### Bluetooth slots and the chord key

Since claude.147 the Hybrid remembers eight hosts (upstream ECK and PFU: four), one connected at a time:

| Keys (hold Fn + the chord key) | What it does | LED |
| --- | --- | --- |
| 1-4 | Selects slot 1-4 | Blue blinks 1-4 times |
| 5-8 | Selects slot 5-8 | Orange blinks once, then blue 1-4 times (slot 7: orange, blue × 3) |
| 0 | USB while it is plugged in, else the last slot | Blue 1 s on USB |
| Q, then 1-8 | Pairs that slot, as `HHKB-Hybrid_1` to `HHKB-Hybrid_8`; its old host is forgotten | Blue blinks while pairing |
| Q, then Delete held + 1-8 (or Z) | Forgets that slot's host (or all) | Orange × 3 |

The **chord key** is a VIA setting (Fn + Ctrl + V, then HHKB Settings → Chords → Chord key; load this release's `via.json`), saved on the keyboard. It applies to every chord these docs write as Fn + Ctrl:

| Chord key | Chords | Taken from the host |
| --- | --- | --- |
| Ctrl (default, as PFU) | Fn + Ctrl + key | Ctrl + F1-F8 and F10 |
| Left Alt | Fn + left Alt + key | Left Alt + F1-F8 and F10 |
| Right Alt (new) | Fn + right Alt + key | Right Alt (in Mac mode Globe) + F1-F8 and F10 |

- **With either Alt, press Fn first,** then Alt, then the key: the host then never sees the Alt (or Globe).
- It goes by position, so the right Alt works whatever the keymap holds there, Globe included.
- **Only the Fn key counts,** not Space held as Fn: Space + Ctrl + 1 stays Ctrl + F1.
- **Slots 5-8 need this version on both chips.** Slots 1-4 keep their pairings. Back on an older version, slots 5-8 don't work and Right Alt reads as Ctrl.

### Mouse key settings

The cursor and the wheel speed up the longer a key is held (QMK's accelerated mode). The nine speeds are Vial's **QMK Settings → Mouse keys** (QMK settings 9-17; not in VIA's HHKB Settings), in milliseconds, saved on the keyboard; Vial's reset puts the defaults back.

| Setting | Default | What it does |
| --- | --- | --- |
| Delay | 10 ms | From the press to the first repeat |
| Interval | 20 ms | Between repeats (one cursor report each) |
| Step size | 8 | Step of the first repeats, in counts; a repeat never moves less |
| Max speed | 10 | Top step = step size × max speed (80 counts by default) |
| Time to max | 30 | Repeats from the first step to the top step (about 0.6 s by default) |
| Wheel delay | 10 ms | From the press to the first wheel repeat |
| Wheel interval | 80 ms | Between the first wheel steps (every wheel step is 1 count) |
| Wheel max speed | 8 | Top wheel rate, × the first: the interval shrinks to wheel interval ÷ this (10 ms by default) |
| Wheel time to max | 40 | Ramp time, × wheel interval (3.2 s by default) |

**Recommended: set Step size to 2,** or 1 for the finest control (the owner's setting now; the other eight are at their defaults). The default 8 (QMK's) moves too far for fine work; with 2 the top step is 20 counts, with 1 it is 10. Vial's reset puts 8 back, so set it again after a reset.

How a held key moves, and the fork's changes from QMK:

- **The press moves 1 count,** so a quick tap is a 1-count nudge (QMK moves a full step). Then the step grows evenly from step size to the top step over time to max repeats; diagonals move at the straight speed.
- **The wheel steps 1 count each time** and speeds up by stepping more often: its rate grows evenly from the first to the top over the ramp time (QMK grows the step instead).
- **Slow speed (ACCEL0, Fn + A; a toggle, standard at start-up):** 2/3 of the speed, the same timing and ramp time: the cursor's step is scaled, the fraction carried to the next step, and the wheel steps at 2/3 of the rate. QMK holds a quarter of top speed instead. Outside the mouse lock each press shows the new speed on the LEDs (two flashes slow, one standard).
- **ACCEL1 / ACCEL2 held** (not in the default keymap): half or full top speed from the press on.
- **In the mouse lock, Fn held:** twice the speed, ramp included; while slow, half the slow speed (a third of standard). Every mode keeps standard's timing.
- **Mouse buttons 1-5 work;** 6-8 do nothing. Auto click and key turbo have their own rates (standard 28 per second, slow 12), set by the same slow toggle, not by these settings.

Every detail: [Vial](docs/vial.md) (Mouse keys, Mouse lock).

### Hold repeat

Hold one of these keys and the keyboard itself releases and presses it over and over, faster than the computer's own key repeat (since claude.140):

| Key | Default keymap (ANSI) |
| --- | --- |
| Arrows: up, down, left, right | Fn + `[`, `/`, `;`, `'` |
| Page Up, Page Down | Fn + L, Fn + `.` |
| Backspace | Delete (above Return) |
| Delete (forward) | Fn + `` ` `` (top right corner) |
| Space (since claude.151) | Tap Space, then press and hold it again within the quick tap time (150 ms); held at once it is Fn. Only for SpaceFn, not a plain Space key |

| Parameter | Value | Change it |
| --- | --- | --- |
| Start | After 250 ms held; a shorter press is one ordinary press | `HOLD_REPEAT_MS` |
| Rate | 27.8 per second: 18 ms down, 18 ms up | `REPEAT_FAST_PERIOD_MS` (36; also auto click and key turbo) |
| On / off | On at the standard speed (start-up); off while slow | Fn + A |
| With Shift | Repeats (selecting text) | |
| With Cmd, Ctrl, Option or Globe | Doesn't start; the computer repeats the key | |
| Another key pressed | Ends it until the key is pressed again | |

- **It goes by the key sent,** not its position, so it follows these keys wherever Vial puts them, in the mouse lock too (Backspace and Delete end a latch there instead).
- **Other keys** repeat with key turbo: Fn + Y, then the key; Esc stops it.
- **Games, or software that needs a key really held down,** see it going up and down: press Fn + A for slow, and it is held as usual.
- No Vial or VIA setting and no LED: the values in the last column are constants in the source ([build your own](#build-test-flash)).

### Rates and speed: Fn + A

One toggle, standard at start-up and after a lost or switched host, sets all of these:

| | Standard | Slow |
| --- | --- | --- |
| Cursor and wheel | × 1 | × 2/3 |
| Auto click, key turbo | 27.8 per second (18 / 18 ms) | 11.9 per second (42 / 42 ms, `REPEAT_SLOW_PERIOD_MS` 84) |
| Hold repeat | On | Off |

### Times at a glance

The fork's timers and ECK's, in one place (details: [Vial](docs/vial.md), [overview](docs/overview.md), [updates](docs/hybrid-update.md)):

| What | Time |
| --- | --- |
| Auto power-off, deep sleep (batteries, SW6 OFF; ECK) | 60 min without a key, 10 min in pairing mode, 1 min without reaching the paired host; any key wakes it |
| Auto power-off, fully off (batteries, SW6 OFF; fork) | 4 h after the last key press, or 15 min without a Bluetooth connection (not while updating); orange 1 s at every power-off; turn on with the switch held 1 s or USB power |
| Update chord (Fn + Ctrl + U) | Allows a firmware update for 5 min; a begun nRF52 update runs on until 30 s without a command |
| SpaceFn | Tapping term 220 ms, quick tap 150 ms (settings) |
| Mouse lock | Unlocks by itself after 15 min without a key press (blue 500 ms) |
| Latch | Lets go after 60 s without input (blue twice) |
| Auto click | Starts with Fn + the latched button within 1 s of the latch |
| Auto click and key turbo rate | Standard 28 per second (18 ms down, 18 ms up), slow 12 per second (42 ms down, 42 ms up; macOS's default key repeat is 12 per second too) |
| Hold repeat | Starts after 250 ms held; 28 per second (18 / 18 ms), at the standard speed only |
| Start-up LED | Over USB: blue 1 s. Over Bluetooth (batteries, USB just unplugged, or Bluetooth selected): blue blinks the slot number (slots 5-8: orange once, then blue 1-4 times) |
| Key turbo | Armed with no key pressed for 10 s: disarms (blue twice) |
| Mouse jiggle | Moves the cursor 1 count right and back after 30 s without input |

Jiggle, auto click and key turbo count as key presses for the auto power-off while a host is awake, so the keyboard stays on; at 5 % battery all three stop.

### Bluetooth updates in this fork

The keyboard (STM32) firmware can't be updated over Bluetooth: use USB. The Bluetooth (nRF52) firmware still updates over Bluetooth with `hybrid_update.py nrf --bluetooth`, but not from the web flasher, whose **Update over Bluetooth** does the STM32 first and stops there.

- **Why:** a Bluetooth update stages the new STM32 image in Bank 1, above the boot stub and below the install header at `0x0800FF80`, which leaves room for 61,312 bytes (`STAGE_MAX` = `0xEF80`, `stm32/hybrid/bank1_stage.h`). The boot stub then copies it to Bank 2. With the mouse fork the STM32 image is about 63,000 bytes, over that limit by about 1.8 KB. Over USB, ST's DFU loader writes Bank 2 directly, which has room for the whole image.
- **What you see:** `hybrid_update.py stm32 --bluetooth` stops with "the STM32 image is N bytes; Bluetooth staging holds 61312", and the web flasher's **Update over Bluetooth** with "the keyboard firmware is N bytes; Bluetooth updates hold 61312". Nothing is written, and the keyboard keeps its firmware (the web flasher then skips the nRF52 too).
- **What to do:** plug in USB, press Fn + Ctrl + U, then `hybrid_update.py stm32 build/hybrid/eck_hybrid.hfb` (or the web flasher's USB update).
- **Not a fix:** the limit is set by the boot stub that keyboards already have installed (it reads `STAGE_MAX` and the header at `0x0800FF80`), so raising it would need a new boot stub on every keyboard and less space for it. Bluetooth updates for the STM32 would come back only if the image shrinks below 61,312 bytes.

## Origin and licence

Borrows code from [aroum/dmk](https://github.com/aroum/dmk) (MIT), including aroum's HHKB Classic port.

MIT ([LICENSE](LICENSE)). Third-party parts keep their own licences: FreeRTOS (MIT), TinyUSB (MIT, `stm32/vendor/tinyusb/LICENSE`), ST CMSIS and LL headers (`stm32/vendor/st/*/LICENSE.md`), Nordic linker script (see [nrf52/README.md](nrf52/README.md)). The released firmware also contains Nordic's SoftDevice and nRF5 SDK code; [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) lists everything in the binaries with its licence and ships with each release. PFU and Topre firmware is not included or redistributed.

ECK is an independent project, not affiliated with or endorsed by PFU Limited or Topre Corporation. HHKB and Happy Hacking Keyboard are trademarks of PFU Limited; Realforce is a trademark of Topre Corporation. They are used here only to name the keyboards ECK runs on.
