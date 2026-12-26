#ifndef MOUSEKEY_H
#define MOUSEKEY_H

#include <stdbool.h>
#include <stdint.h>

#include "FreeRTOS.h"

/* Mouse keys (K_MS_*, KIND_MOUSE): cursor, buttons 1-5, wheel and pan, with QMK's accelerated
 * mode. Reports go out through usb_process_mouse(). */

/* Speeds, in the order of Vial's QMK settings 9-17 (Mouse keys tab); times in ms. Vial builds keep
 * them in their own EEPROM record (via/vial.c); other builds use the defaults. */
typedef struct {
    uint16_t delay;             /* 9: press to first repeat */
    uint16_t interval;          /* 10: between repeats (0 counts as 1) */
    uint16_t move_delta;        /* 11: first repeat's step; a repeat never moves less (the press: 1) */
    uint16_t max_speed;         /* 12: top speed = move_delta * max_speed */
    uint16_t time_to_max;       /* 13: repeats to top speed */
    uint16_t wheel_delay;       /* 14: press to first repeat */
    uint16_t wheel_interval;    /* 15: the first repeats' interval (0 counts as 1) */
    uint16_t wheel_max_speed;   /* 16: top rate, x the first (the interval shrinks to 15 / 16) */
    uint16_t wheel_time_to_max; /* 17: ramp time = 17 x 15 ms (fork: the wheel always steps 1 count) */
    uint16_t reserved;          /* pads the record to whole words */
} mousekey_config_t;
#define MOUSEKEY_CONFIG_FIELDS 9

extern mousekey_config_t mousekey_config;
void mousekey_config_defaults(mousekey_config_t *config);

/* Handles a mouse key press or release; false when key is not a mouse key. */
bool mousekey_process(uint32_t key, bool pressed, TickType_t now);

/* True while mousekey_check_timeouts has something to time: a movement or wheel key held, auto
 * click, jiggle, the lock (its idle end). */
bool mousekey_has_active(void);

/* Sends the repeats that are due; returns ticks until the next one (portMAX_DELAY: none). */
TickType_t mousekey_check_timeouts(TickType_t now);

/* Releases every button and stops all movement (sends a report if a button was held). */
void mousekey_clear(void);

/* Jiggle (K_MOUSE_JIGGLE, locked or not): while on, after 30 s without input (mouse keys, key
 * presses via mousekey_activity) it sends 1 right and 1 back (USB or Bluetooth), keeping the host
 * awake; the host gone, it ends (mousekey_host_lost), and without one it can't start. Blue
 * (LED 0): on, its jiggle pattern; off, two flashes (both at once, over whatever is lit); each
 * jiggle blue / orange / blue, 100 ms each, not shown while the LED is busy (orange lit, the lock's
 * blue, key turbo). Any key press but Fn turns it off
 * (app/keyboard.c). RAM only. */
void mousekey_jiggle_on(TickType_t now);   /* the jiggle key: on (again), never off */
void mousekey_jiggle_stop(TickType_t now); /* a key press: off with two blue flashes */
void mousekey_jiggle_off(void); /* key turbo started: off silently, nothing left to show */
bool mousekey_jiggling(void);
void mousekey_activity(TickType_t now);
/* Whether a host takes reports (USB mounted and awake, or Bluetooth the transport and connected), set
 * before each key event (platform/indicators_system_fork.inc). While none does, the mouse lock, jiggle,
 * key turbo and Globe don't start and show nothing (app/keyboard_fork.inc; owner, 2026-12-09) */
bool mousekey_host_set(bool awake); /* true once: a host took reports and none does now */
bool mousekey_host_awake(void);
/* The host gone (online to offline): the lock (latch, auto click) and jiggle end and the global
 * speed is standard again, silently, and blue
 * flashes twice, whether anything ran or not; not within 5 s of a host switch (owner, 2026-12-09) */
void mousekey_host_lost(TickType_t now);
/* A host switch (Fn+Ctrl: slot, pairing, USB): the lock and jiggle end, speed standard, silently */
void mousekey_host_switch(TickType_t now);
/* A jiggle (blue, orange, blue) or a stop (blue twice): true while it overrides both LEDs (*blue,
 * *orange: lit now); busy: a jiggle's pattern is dropped */
bool mousekey_jiggle_led(TickType_t now, bool busy, bool *blue, bool *orange);
/* Batteries (hybrid/hybrid_power.c): jiggle or auto click running
 * keeps the keyboard awake, as a key press would; at a low battery both stop, without flashes */
bool mousekey_keeps_awake(void);
void mousekey_repeats_stop(TickType_t now);

/* Mouse lock (K_MOUSE_LOCK; key filtering in app/keyboard.c): state and its LED pattern. Left 15 min
 * without a key (a mouse key held or auto click counts, jiggle doesn't) it ends by itself, as by its
 * key (blue 500 ms); jiggle goes on (owner, 2026-12-14). */
void mousekey_lock_set(bool on, TickType_t now);
bool mousekey_locked(void);
/* Not locked: the unlock's blue 500 ms anyway (the lock-off key pressed while unlocked) */
void mousekey_unlocked_show(TickType_t now);
/* The lock's Fn held (app/keyboard.c): at standard speed cursor and wheel twice as fast (ramp
 * included); while slow, cursor and wheel at half the slow speed (1/3 of standard). Off when
 * unlocked. */
void mousekey_fast(bool on);
bool mousekey_fast_on(void);
/* A key the lock ignores, pressed (down) or released (app/keyboard.c): orange lit while any is
 * held (no minimum); then 1 s without the periodic flash */
void mousekey_lock_warn(bool down, TickType_t now);
/* The lock's latch: a button held down after its keys are released (Fn + that button while
 * locked; app/keyboard.c). button: K_MS_BTN1-5, or 0 to let go; unlocking lets go too. */
void mousekey_latch(uint32_t button);
/* Starting a latch in the lock (app/keyboard.c): the latched 300 ms flash at once, every 1 s from it.
 * Left 60 s without a key (a mouse key held counts) it lets go by itself, blue twice. */
void mousekey_latch_start(uint32_t button, TickType_t now);
uint32_t mousekey_latched(void); /* the latched button's K_MS_BTN*, or 0 */
/* Delete while locked: ends the latch and auto click, still locked; when one was on, blue flashes
 * twice (100 ms on, 100 ms off; orange dark meanwhile). Nothing on: does nothing. */
void mousekey_lock_free(TickType_t now);
/* The lock's auto click: button (K_MS_BTN1-5, 0 stops) clicks once per period, starting with a
 * press at now, down for half of it; unlocking stops it. The rate follows the global speed:
 * standard (start-up) 28 per second, slow 12 (keys/repeat.h); a slow toggle restarts the clicking
 * at once at the new rate. */
void mousekey_autoclick(uint32_t button, TickType_t now);
uint32_t mousekey_autoclicking(void); /* the clicking button's K_MS_BTN*, or 0 */
/* Cmd, Ctrl or Option held (app/keyboard.c): auto click lets go and waits; released, it clicks
 * again from then (no Cmd + clicks by accident) */
void mousekey_autoclick_pause(bool paused, TickType_t now);
/* While locked, the Fn layer's ACCEL0 key toggles slow (ACCEL0's speed); unlocking ends it. */
/* The speed's flashes once at once, as after a slow toggle (the lock-on key while locked) */
void mousekey_speed_show(TickType_t now);
/* Global slow speed (Fn+A / ACCEL0, locked or not): RAM only, standard at start-up; also the
 * rate of auto click and key turbo (standard 28 per second, slow 12); slow turns hold repeat off
 * (app/keyboard_fork.inc) */
void mousekey_slow_toggle(TickType_t now);
bool mousekey_slow(void);
void mousekey_speed_reset(void); /* tests: start-up speeds, jiggle off */
/* The mouse LED (orange): true while it has something to show (*on: lit now). Lock: orange
 * 500 ms, 500 ms dark, then the speed: a 100 ms flash (two while slow), every 1.5 s for as long as
 * the lock lasts; while a button is latched one 300 ms flash every 1 s instead (the speed not shown), at once
 * when it starts; while auto clicking orange is lit for the first 10 ms of each click and nothing else
 * shows (blue dark); Delete ending a latch or auto click: two blue flashes (mousekey_lock_free); unlock: blue
 * 500 ms, then dark. Outside the lock, a slow toggle (ACCEL0): the new speed once (one flash
 * standard, two slow), no repeat. */
typedef struct {
    bool orange_shown, orange; /* the lock overrides orange (LED 1); lit now */
    bool blue_shown, blue;     /* the lock overrides blue (LED 0): its sequence, Delete's flashes,
                                * auto click (dark); lit now */
    TickType_t left;           /* ticks until it next changes (portMAX_DELAY: nothing timed) */
} mousekey_lock_leds_t;
/* Both colours and the next change in one pass; false: nothing to show (not locked, and no
 * sequence or slow toggle flashes running). */
bool mousekey_lock_leds(TickType_t now, mousekey_lock_leds_t *o);
/* After a one-off pattern (from = its end; also the power module's blinks, hybrid_power.c): no
 * periodic flash for 1 s (claude.111; was 2 s), then one at once. Locked only; a longer pause wins. */
void mousekey_lock_pause(TickType_t from);

/* True while a key that pressed Globe (K_GLOBE) is still down (app/keyboard_fork.inc) */
bool keyboard_globe_held(void);

#endif /* MOUSEKEY_H */
