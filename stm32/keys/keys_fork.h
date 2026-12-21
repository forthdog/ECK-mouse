/* Mouse fork: keycodes, included by keys.h after its KIND_* values */
#ifndef KEYS_FORK_H
#define KEYS_FORK_H

// 0x20000000 is KIND_CONSUMER (above)
// Mouse keys: the low byte is QMK's/VIA's keycode (0xCD-0xDF). Not a raw HID code: 0xC0-0xDF are macros.
#define KIND_MOUSE 0x40000000

// Mouse keys (QMK MS_* / KC_MS_*, VIA 0x00CD-0x00DF); stm32/keys/mousekey.c
#define VIA_MOUSE_FIRST 0x00CD
#define VIA_MOUSE_LAST 0x00DF
#define K_MS_UP (KIND_MOUSE | 0xCD)
#define K_MS_DOWN (KIND_MOUSE | 0xCE)
#define K_MS_LEFT (KIND_MOUSE | 0xCF)
#define K_MS_RIGHT (KIND_MOUSE | 0xD0)
#define K_MS_BTN1 (KIND_MOUSE | 0xD1)
#define K_MS_BTN2 (KIND_MOUSE | 0xD2)
#define K_MS_BTN3 (KIND_MOUSE | 0xD3)
#define K_MS_BTN4 (KIND_MOUSE | 0xD4)
#define K_MS_BTN5 (KIND_MOUSE | 0xD5)
#define K_MS_BTN6 (KIND_MOUSE | 0xD6)
#define K_MS_BTN7 (KIND_MOUSE | 0xD7)
#define K_MS_BTN8 (KIND_MOUSE | 0xD8)
#define K_MS_WH_UP (KIND_MOUSE | 0xD9)
#define K_MS_WH_DOWN (KIND_MOUSE | 0xDA)
#define K_MS_WH_LEFT (KIND_MOUSE | 0xDB)
#define K_MS_WH_RIGHT (KIND_MOUSE | 0xDC)
#define K_MS_ACCEL0 (KIND_MOUSE | 0xDD)
#define K_MS_ACCEL1 (KIND_MOUSE | 0xDE)
#define K_MS_ACCEL2 (KIND_MOUSE | 0xDF)
// Mouse lock (custom keycode after System 1/2, stm32/via/via.json): app/keyboard.c
#define K_MOUSE_LOCK 0x7E02
// Mouse jiggle (the next custom keycode): keeps the host awake (keys/mousekey.c)
#define K_MOUSE_JIGGLE 0x7E03
// Key turbo (the next custom keycode): one key pressed over and over until Esc (keys/turbo.c)
#define K_KEY_TURBO 0x7E04
// Globe (the next custom keycode): consumer usage 0x29D (AC Next Keyboard Layout Select) held as
// long as the key; macOS takes it as the Globe key (owner, 2026-12-03, Bluetooth: tap, Globe+E,
// Globe+F and most others; no Globe shortcut with an arrow works, Globe+Ctrl+arrows included, 2026-12-04)
#define K_GLOBE 0x7E05
#define CONSUMER_AC_NEXT_KBD_LAYOUT (KIND_CONSUMER | 0x29D)
// Mouse lock on / off (the next two custom keycodes): the lock key's two halves, so a press
// gives the same state whatever the state before (no need to look at the LED; owner, 2026-12-15).
// On while locked: the speed's flashes once (as Fn+A shows it); off while unlocked: the unlock's blue all the same, nothing sent
#define K_MOUSE_LOCK_ON 0x7E06
#define K_MOUSE_LOCK_OFF 0x7E07

#endif /* KEYS_FORK_H */
