/* Tests: one colour or the timeout of mousekey_lock_leds() at a time, as the old per-colour API, with
 * the jiggle's / stops' pattern over it as platform/indicators_system_fork.inc lays it */
#ifndef LOCK_LEDS_COMPAT_H
#define LOCK_LEDS_COMPAT_H
#include "mousekey.h"
static inline bool mousekey_lock_led(TickType_t now, bool *on) {
    mousekey_lock_leds_t l;
    mousekey_lock_leds(now, &l);
    bool blue, orange;
    bool over = mousekey_jiggle_led(now, false, &blue, &orange);
    *on = over ? orange : l.orange;
    return over || l.orange_shown;
}
static inline bool mousekey_lock_led_blue(TickType_t now, bool *on) {
    mousekey_lock_leds_t l;
    mousekey_lock_leds(now, &l);
    bool blue, orange;
    bool over = mousekey_jiggle_led(now, false, &blue, &orange);
    *on = over ? blue : l.blue;
    return over || l.blue_shown;
}
static inline TickType_t mousekey_lock_led_timeout(TickType_t now) {
    mousekey_lock_leds_t l;
    mousekey_lock_leds(now, &l);
    return l.left;
}
#endif
