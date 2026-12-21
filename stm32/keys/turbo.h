/* Key turbo (K_KEY_TURBO): one ordinary key pressed and released over and over until Esc.
 * The turbo key arms it; the next ordinary key pressed (Fn released) becomes the repeating key.
 * The rate follows the global mouse speed (ACCEL0, Fn+A; keys/repeat.h): standard (start-up) 25 per
 * second, slow 10; Fn+A while a key repeats changes it at once. The turbo key while a key repeats
 * stops it and arms, as from nothing (cancelled or timed out, nothing repeats). Other keys type as
 * usual while a key repeats; Esc stops it (and is not sent). Key filtering: app/keyboard.c. RAM only. */
#ifndef TURBO_H
#define TURBO_H

#include <stdbool.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#include "repeat.h"

#define TURBO_ARM_MS 10000U    /* armed with no key pressed: back to what it was doing (blue flashes twice) */

/* Ordinary keys that can repeat: letters to F24 (HID 0x04-0x73) but Esc */
bool turbo_key_ok(uint32_t key);

void turbo_arm(TickType_t now);      /* the turbo key: arms it, or disarms it when armed */
bool turbo_armed(void);
uint8_t turbo_target(void);          /* the repeating key's HID code, or 0 */
void turbo_start(uint8_t keycode, TickType_t now); /* armed: this key repeats (the same: keeps going) */
/* Esc (shown: blue flashes twice), no host or the mouse lock (not shown): the key up, disarmed */
void turbo_stop(TickType_t now, bool shown);
/* The repeating key held on the keyboard: it is the key's own until released (no turbo presses),
 * then the presses start again from its release */
void turbo_hold(bool held, TickType_t now);

/* Cmd, Ctrl or Option held (app/keyboard.c): no presses, the key up, so a repeating Q never
 * becomes Cmd + Q; released, the presses start again from then */
void turbo_pause(bool paused, TickType_t now);

bool turbo_has_active(void);
TickType_t turbo_check_timeouts(TickType_t now); /* sends the presses and releases */

/* LED: armed, orange flashes at once (100 ms on / off); the arm cancelled (the turbo key again)
 * or timing out, and Esc, blue twice; a key repeating, orange for the first 10 ms of each press,
 * nothing else. True while it overrides both LEDs (*blue, *orange: lit now). */
bool turbo_led(TickType_t now, bool *blue, bool *orange);
TickType_t turbo_led_timeout(TickType_t now); /* portMAX_DELAY: nothing to show */

void turbo_reset(void); /* tests: off */

#endif /* TURBO_H */
