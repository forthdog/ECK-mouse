/* See repeat.h */
#include "repeat.h"

bool mousekey_slow(void); /* keys/mousekey.h (not included: the tests stub it) */

/* True for the first `on` ticks of each period from r->at; *left: ticks to the next change */
static bool repeat_on(const repeat_t *r, TickType_t now, TickType_t on, TickType_t *left) {
    TickType_t p = pdMS_TO_TICKS(r->slow ? REPEAT_SLOW_PERIOD_MS : REPEAT_FAST_PERIOD_MS), t = (now - r->at) % p;
    if (on == 0) on = p / 2;
    bool lit = t < on;
    *left = lit ? on - t : p - t;
    return lit;
}

void repeat_start(repeat_t *r, TickType_t now) {
    r->at = now;
    r->slow = mousekey_slow();
}

bool repeat_step(repeat_t *r, TickType_t now, TickType_t *left) {
    if (mousekey_slow() != r->slow) repeat_start(r, now); /* Fn+A: the new rate at once, with a press */
    return repeat_on(r, now, 0, left);
}

bool repeat_lit(const repeat_t *r, TickType_t now, TickType_t *left) {
    return repeat_on(r, now, pdMS_TO_TICKS(REPEAT_FLASH_MS), left);
}

bool repeat_half(TickType_t t, TickType_t *left) {
    TickType_t half = pdMS_TO_TICKS(REPEAT_BLINK_HALF_MS);
    *left = half - t % half;
    return (t / half) & 1U;
}

TickType_t repeat_blink_end(const repeat_blink_t *b) { return b->at + 2U * b->n * pdMS_TO_TICKS(REPEAT_BLINK_HALF_MS); }

void repeat_blink_start(repeat_blink_t *b, uint8_t n, TickType_t now) {
    b->n = n;
    b->at = now;
}

bool repeat_blink(repeat_blink_t *b, TickType_t now, bool *on, TickType_t *left) {
    if (!b->n) return false;
    TickType_t t = now - b->at;
    if (t >= 2U * b->n * pdMS_TO_TICKS(REPEAT_BLINK_HALF_MS)) {
        b->n = 0;
        return false;
    }
    *on = repeat_half(t, left); /* dark first (a clean start, whatever was lit), over at the last flash's end */
    return true;
}
