#include <stdio.h>
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include "keys.h"

static uint16_t persistent = 1, held, default_layer = 1; // as layers.c: effective = persistent | held
static uint8_t system_id, modes[2];
static bool suspended;
uint16_t layers_get_state(void) { return persistent | held; }
uint16_t layers_get_persistent_state(void) { return persistent; }
void layers_set_state(uint16_t s) { persistent = s; }
uint16_t layers_get_default(void) { return default_layer; }
uint8_t eck_get_system(void) { return system_id; }
void eck_set_system(uint8_t s) { system_id = s; }
uint8_t eck_get_led_mode(uint8_t i) { return modes[i]; }
bool tud_suspended(void) { return suspended; }
static bool mounted = true;
bool tud_mounted(void) { return mounted; }
#include "task.h"
static TickType_t ticks;
TickType_t xTaskGetTickCount(void) { return ticks; }
#include "mousekey.h" /* tests/eck_mocks */
/* Mouse lock stubs: the LED pattern itself is tested in test_mousekey.c */
static bool locked, lock_led_shown, lock_led_lit;
void mousekey_lock_set(bool on, TickType_t now) { (void)now; locked = on; lock_led_shown = true; lock_led_lit = false; }
bool mousekey_locked(void) { return locked; }
static bool lock_blue_shown, lock_blue_lit;
bool mousekey_lock_leds(TickType_t now, mousekey_lock_leds_t *o) {
    (void)now;
    o->orange_shown = lock_led_shown;
    o->orange = lock_led_lit;
    o->blue_shown = lock_blue_shown;
    o->blue = lock_blue_lit;
    o->left = 0xFFFFFFFFUL;
    return lock_led_shown || lock_blue_shown;
}
static bool jiggling, jiggle_awake, jiggle_shown, jiggle_lit;
bool mousekey_jiggling(void) { return jiggling; }
void mousekey_jiggle_off(void) { jiggling = false; }
static bool host_was; /* as mousekey.c: no host at start-up */
bool mousekey_host_set(bool awake) {
    bool lost = host_was && !awake;
    host_was = jiggle_awake = awake;
    return lost;
}
static int host_lost_flashes; /* host losses: each ends the lock and jiggle, blue twice (test_keyboard_lock.c) */
void mousekey_host_lost(TickType_t now) {
    (void)now;
    locked = jiggling = false;
    host_lost_flashes++;
}
static bool jiggle_busy;
/* Key turbo stubs: its pattern is tested in test_turbo.c */
static bool turbo_active, turbo_shown, turbo_blue_lit, turbo_orange_lit;
bool turbo_has_active(void) { return turbo_active; }
static bool turbo_stop_shown;
void turbo_stop(TickType_t now, bool shown) { (void)now; turbo_stop_shown = shown; turbo_active = false; }
bool turbo_led(TickType_t now, bool *blue, bool *orange) {
    (void)now;
    *blue = turbo_blue_lit;
    *orange = turbo_orange_lit;
    return turbo_shown;
}
TickType_t turbo_led_timeout(TickType_t now) { (void)now; return 0xFFFFFFFFUL; }
static bool jiggle_orange_lit;
bool mousekey_jiggle_led(TickType_t now, bool busy, bool *blue, bool *orange) {
    (void)now;
    jiggle_busy = busy;
    *blue = jiggle_lit;
    *orange = jiggle_orange_lit;
    return jiggle_shown && !busy;
}
static bool globe;
bool keyboard_globe_held(void) { return globe; }
#include "stm32l0xx.h"
static gpio_t gpioa;
gpio_t *GPIOA = &gpioa;
#include "indicators_system.c"
#define state layers_get_state() // the effective state, as the core sees it
/* LED pin state from the last BSRR write (set bits 0-15, reset bits 16-31). */
static bool led(int pin) { return (gpioa.BSRR >> pin) & 1U; }

int main(void) {
    keyboard_platform_init();
    assert(state == 1);
    assert(!indicators_process_key(MO(1), true));
    held = 2; // Layer 1 is held by the core via MO(1) or LT(1, KC_DEL).
    assert(!indicators_process_key(K_SPC, true));
    assert(!indicators_process_key(K_SPC, false));
    assert(system_id == 0 && state == 3);
    modes[0] = 3;
    keyboard_platform_tick(500);
    assert(led(8));

    assert(indicators_process_key(ECK_SYSTEM_2, true));
    assert(system_id == 1 && state == 7);
    assert(indicators_process_key(ECK_SYSTEM_2, false));
    assert(system_id == 1 && state == 7);
    assert(indicators_process_key(ECK_SYSTEM_1, false));
    assert(system_id == 1 && state == 7);
    assert(indicators_process_key(ECK_SYSTEM_1, true));
    assert(system_id == 0 && state == 3);
    assert(indicators_process_key(ECK_SYSTEM_2, true));
    held = 0; // releasing the layer key: the system switch didn't latch layer 1
    assert(state == 5 && persistent == 5);
    assert(indicators_process_key(ECK_SYSTEM_1, true));

    // After DF(1) the System keys put layer 2 over layer 1, not back over layer 0
    default_layer = persistent = 2;
    assert(indicators_process_key(ECK_SYSTEM_2, true) && state == 6);
    assert(indicators_process_key(ECK_SYSTEM_1, true) && state == 2);
    default_layer = 1;

    persistent = 1;
    keyboard_platform_tick(500);
    assert(!led(8));
    assert(indicators_process_key(ECK_SYSTEM_2, true));
    assert(system_id == 1 && state == 5);
    assert(!indicators_process_key(MO(3), true));
    modes[0] = 2;
    modes[1] = 4;
    indicators_hid_leds(2);
    keyboard_platform_tick(500);
    assert(led(8) && led(9));
    suspended = true;
    keyboard_platform_tick(500);
    assert(!led(8) && !led(9));
    // Notify blinks: 300 ms on, 300 ms off, over the LED's own state, then back to it.
    suspended = false;
    modes[0] = 0;
    ticks = 1000;
    indicators_blink(2);
    const TickType_t at[] = {1000, 1299, 1300, 1600, 1900, 2200};
    const bool on[] = {true, true, false, true, false, false};
    for (unsigned i = 0; i < sizeof(at) / sizeof(at[0]); i++) {
        keyboard_platform_tick(at[i]);
        assert(led(8) == on[i]);
    }
    /* Globe held: blue on steadily over its LED mode, off again after; not while the host sleeps */
    modes[0] = 0;
    globe = true;
    keyboard_platform_tick(ticks);
    assert(led(8));
    suspended = true;
    keyboard_platform_tick(ticks);
    assert(!led(8));
    suspended = false;
    globe = false;
    keyboard_platform_tick(ticks);
    assert(!led(8));
    puts("indicators: Globe held lights blue");
    gpioa.MODER = 0xFFFFFFFFU;
    indicators_init();
    assert(((gpioa.MODER >> 16) & 0xF) == 0x5 && gpioa.BRR == ((1U << 8) | (1U << 9)));
    /* Mouse lock: LED 1 follows the lock's pattern whatever its mode; no host ends the lock */
    modes[0] = modes[1] = 0;
    mousekey_lock_set(true, ticks);
    lock_led_lit = true;
    keyboard_platform_tick(ticks);
    assert(led(9) && locked);
    lock_led_lit = false;
    keyboard_platform_tick(ticks);
    assert(!led(9) && locked);
    lock_blue_shown = lock_blue_lit = true; /* the lock's sequence drives blue too */
    keyboard_platform_tick(ticks);
    assert(led(8) && !led(9));
    lock_blue_lit = false;
    keyboard_platform_tick(ticks);
    assert(!led(8));
    lock_blue_shown = false;
    int lost = host_lost_flashes;
    suspended = true; /* host asleep: unlocked (mousekey_host_lost: blue twice) */
    keyboard_platform_tick(ticks);
    assert(!locked && host_lost_flashes == lost + 1);
    keyboard_platform_tick(ticks); /* still none: no second loss */
    assert(host_lost_flashes == lost + 1);
    suspended = false;
    keyboard_platform_tick(ticks);
    mousekey_lock_set(true, ticks);
    mounted = false; /* unplugged (a Classic has no other transport) */
    keyboard_platform_tick(ticks);
    assert(!locked && host_lost_flashes == lost + 2);
    mounted = true;
    keyboard_platform_tick(ticks);
    lock_led_shown = false;
    turbo_active = true; /* key turbo: the host gone, it ends silently (the loss shows) */
    keyboard_platform_tick(ticks);
    assert(turbo_active);
    suspended = true;
    keyboard_platform_tick(ticks);
    assert(!turbo_active && !turbo_stop_shown && host_lost_flashes == lost + 3);
    suspended = false;
    keyboard_platform_tick(ticks);

    /* Jiggle: its blue flashes win over blue's mode, but wait while orange is lit or the lock's
     * sequence holds blue; ends (a stop shown) once no host is awake (asleep, unplugged) */
    jiggling = true;
    jiggle_shown = jiggle_lit = true;
    keyboard_platform_tick(ticks);
    assert(led(8) && jiggle_awake && !jiggle_busy);
    jiggle_lit = false;
    keyboard_platform_tick(ticks);
    assert(!led(8));
    jiggle_orange_lit = true; /* a jiggle's orange middle: orange, blue dark */
    keyboard_platform_tick(ticks);
    assert(!led(8) && led(9));
    jiggle_orange_lit = false;
    jiggle_lit = true;
    mousekey_lock_set(true, ticks); /* orange lit: the flash waits */
    lock_led_shown = lock_led_lit = true;
    keyboard_platform_tick(ticks);
    assert(jiggle_busy && led(9));
    lock_led_lit = false;
    lock_blue_shown = true; /* the lock's blue sequence: waits too */
    keyboard_platform_tick(ticks);
    assert(jiggle_busy);
    lock_blue_shown = false;
    keyboard_platform_tick(ticks);
    assert(!jiggle_busy && led(8) && !led(9)); /* free: shown */
    lock_led_shown = false;
    mousekey_lock_set(false, ticks);
    /* Key turbo: both LEDs follow its pattern; the jiggle's flashes wait meanwhile */
    turbo_shown = turbo_orange_lit = true;
    keyboard_platform_tick(ticks);
    assert(led(9) && !led(8) && jiggle_busy);
    turbo_orange_lit = false;
    turbo_blue_lit = true;
    keyboard_platform_tick(ticks);
    assert(led(8) && !led(9) && jiggle_busy);
    turbo_shown = turbo_blue_lit = false;
    keyboard_platform_tick(ticks);
    assert(!jiggle_busy);
    jiggle_shown = false;
    int stops = host_lost_flashes;
    suspended = true;
    keyboard_platform_tick(ticks);
    assert(!jiggling && !jiggle_awake && host_lost_flashes == stops + 1);
    suspended = false;
    keyboard_platform_tick(ticks);
    assert(!jiggling && jiggle_awake); /* the host back: jiggle stays off */
    jiggling = true;
    mounted = false;
    keyboard_platform_tick(ticks);
    assert(!jiggling && !jiggle_awake && host_lost_flashes == stops + 2);
    mounted = true;
    keyboard_platform_tick(ticks);
    assert(!jiggling && jiggle_awake);
    return 0;
}
