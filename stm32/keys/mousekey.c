/* Mouse keys: QMK's accelerated mode (keycodes MS_* / KC_MS_*, VIA 0x00CD-0x00DF).
 *
 * A movement key moves the cursor 1 count at once (a tap shorter than `delay` is a 1-count nudge),
 * again after `delay`, then every `interval`, speeding up from `move_delta` to
 * `move_delta * max_speed` over `time_to_max` repeats; the wheel works the same way with its own
 * timer and settings (first step 1). ACCEL0 (slow, a toggle): the same acceleration at half of
 * each step (at least 1; the wheel: steps 2x as far apart; owner, 2026-12-05, was a quarter);
 * ACCEL1/2 held: half or full top
 * speed, from the press on.
 * Defaults are QMK's. Differences: the press moves 1 count (QMK: `move_delta`), a repeat never
 * moves less than `move_delta` (QMK's second step is 2 counts after a first of 8), and ACCEL0
 * scales the ramp (QMK: a fixed quarter of top). */
#include "mousekey.h"

#include "keys.h"
#include "repeat.h"
#include "usb.h"
#include "usb_fork.h"

#define MK_WHEEL_DELTA 1

/* Direction bits: cursor and wheel alike */
#define DIR_UP 0x01
#define DIR_DOWN 0x02
#define DIR_LEFT 0x04
#define DIR_RIGHT 0x08

/* Auto click's two rates (standard 28 per second, slow 10) and press rhythm: keys/repeat.h (shared
 * with key turbo) */
#define MK_BUTTONS 5 /* the report has buttons 1-5; BTN6-8 do nothing */
#define MK_JIGGLE_IDLE_MS 30000U /* jiggle: after this long without input */

/* QMK's defaults (MOUSEKEY_DELAY ... MOUSEKEY_WHEEL_TIME_TO_MAX) */
#define MK_DEFAULTS                                                                                \
    {.delay = 10, .interval = 20, .move_delta = 8, .max_speed = 10, .time_to_max = 30,              \
     .wheel_delay = 10, .wheel_interval = 80, .wheel_max_speed = 8, .wheel_time_to_max = 40}

mousekey_config_t mousekey_config = MK_DEFAULTS;

void mousekey_config_defaults(mousekey_config_t *config) { *config = (mousekey_config_t)MK_DEFAULTS; }

static uint8_t s_buttons;
static uint8_t s_latched; /* a button held by the lock's latch (Fn + button), not by its key */
/* Auto click (lock only): s_auto's button goes down and up once per period of s_ac, down
 * for its first half (keys/repeat.h); the period follows s_slow */
static uint8_t s_auto;
static bool s_auto_down;
static bool s_auto_paused; /* Cmd, Ctrl or Option held: no clicks (no Cmd + click by accident) */
static repeat_t s_ac;      /* the clicks' rhythm (keys/repeat.h) */

/* Jiggle: on, last input or jiggle; its blue flashes to show. The host: mousekey_host_set */
static bool s_jiggle;
static bool s_host_awake; /* a host takes reports (mousekey_host_set, before each key event); none at start-up */
static TickType_t s_jiggle_at;
static repeat_blink_t s_jiggle_blink; /* two blue flashes: a jiggle or a stop (jiggle, latch, auto click, host) */
static bool s_jiggle_now;  /* the jiggle key's or a stop's: shown whatever else is lit; else (each
                            * jiggle) dropped while the LED is busy */
static bool s_jiggle_tick; /* a jiggle: orange between the two, unlike every one-colour pattern */

static uint8_t buttons(void) { return (uint8_t)(s_buttons | s_latched | (s_auto_down ? s_auto : 0)); }

static TickType_t s_lock_in; /* the lock's last input (any key; a mouse key held or auto click counts) */

static uint8_t s_move;  /* DIR_* held for the cursor */
static uint8_t s_wheel; /* DIR_* held for the wheel (left/right = pan) */
static uint8_t s_accel; /* bit n: ACCEL n held */
static bool s_slow; /* global standard/slow speed: each ACCEL0 (Fn+A) press toggles it, locked or not;
                     * RAM only, so standard at start-up; lock and unlock leave it, losing or
                     * switching the host makes it standard (host_end) */
static bool s_fast;  /* the lock's Fn held: standard speed, cursor and wheel twice as fast; slow,
                     * cursor and wheel at half the slow speed (1/4 of standard) */
static repeat_blink_t s_shot; /* a slow toggle: the new speed once, orange 100 ms on / off, one or two */

/* Sets s_auto_down for now; returns ticks to its next edge (portMAX_DELAY: not clicking) */
static TickType_t auto_phase(TickType_t now) {
    if (!s_auto || s_auto_paused) { s_auto_down = false; return portMAX_DELAY; }
    TickType_t left;
    s_auto_down = repeat_step(&s_ac, now, &left);
    return left;
}
static uint16_t s_move_repeat, s_wheel_repeat;
static TickType_t s_move_at, s_wheel_at; /* last cursor / wheel step */

/* The cursor's (wheel false) or the wheel's step now. The wheel's steps start at 1 count, so slow
 * goes by time instead for it (mousekey_check_timeouts) */
static uint8_t speed_unit(bool wheel) {
    const mousekey_config_t *c = &mousekey_config;
    unsigned delta = wheel ? MK_WHEEL_DELTA : c->move_delta;
    unsigned max_speed = wheel ? c->wheel_max_speed : c->max_speed;
    unsigned time_to_max = wheel ? c->wheel_time_to_max : c->time_to_max;
    unsigned repeat = wheel ? s_wheel_repeat : s_move_repeat;
    bool slow = s_slow && !wheel;
    bool fast = s_fast && !s_slow; /* the lock's Fn (standard speed) */
    uint8_t accel = (uint8_t)((s_accel & ~0x01U) | (slow ? 0x01U : 0));
    if (delta == 0) delta = 1;
    if (delta > 127) delta = 127;
    unsigned top = delta * (max_speed ? max_speed : 1), unit;
    if (accel & 0x04) unit = top;
    else if (accel & 0x02) unit = top / 2;
    else {
        if (repeat == 0) return 1; /* the press itself: a 1-count nudge (QMK: delta), slow or not */
        if (repeat >= time_to_max) unit = top;
        else unit = top * repeat / time_to_max;
        if (unit < delta) unit = delta;
        if (accel & 0x01) unit /= 2; /* slow keeps the acceleration, at half (fork; ECK: a quarter; QMK: top / 4) */
        if (fast) unit *= 2;         /* the lock's Fn: twice, ramp included */
    }
    if (unit > 127) unit = 127;
    return (uint8_t)(unit ? unit : 1);
}

/* -unit, 0 or +unit from two opposite direction bits (both held: none) */
static int8_t axis(uint8_t dirs, uint8_t neg, uint8_t pos, uint8_t unit) {
    bool n = dirs & neg, p = dirs & pos;
    return (int8_t)(n == p ? 0 : (p ? unit : -(int)unit));
}

/* One report: the cursor and/or the wheel step, with the current buttons */
static void send(bool move, bool wheel) {
    int8_t x = 0, y = 0, v = 0, h = 0;
    if (move) {
        uint8_t u = speed_unit(false);
        x = axis(s_move, DIR_LEFT, DIR_RIGHT, u);
        y = axis(s_move, DIR_UP, DIR_DOWN, u);
        if (x && y) { /* diagonal: same speed as straight (1/sqrt 2 = 181/256), as QMK */
            x = (int8_t)(x * 181 / 256);
            y = (int8_t)(y * 181 / 256);
            if (!x) x = s_move & DIR_RIGHT ? 1 : -1;
            if (!y) y = s_move & DIR_DOWN ? 1 : -1;
        }
    }
    if (wheel) {
        uint8_t u = speed_unit(true);
        v = axis(s_wheel, DIR_DOWN, DIR_UP, u); /* HID wheel: positive scrolls up */
        h = axis(s_wheel, DIR_LEFT, DIR_RIGHT, u);
    }
    usb_process_mouse(buttons(), x, y, v, h);
}

bool mousekey_process(uint32_t key, bool pressed, TickType_t now) {
    if ((key & 0xFF000000) != KIND_MOUSE) return false;
    s_jiggle_at = s_lock_in = now; /* input */
    uint8_t code = (uint8_t)key;
    if (code >= 0xCD && code <= 0xD0) { /* up, down, left, right */
        uint8_t bit = (uint8_t)(1U << (code - 0xCD));
        if (pressed) {
            if (!s_move) { s_move_repeat = 0; s_move_at = now; }
            s_move |= bit;
            send(true, false);
        } else {
            s_move &= (uint8_t)~bit;
        }
    } else if (code >= 0xD1 && code <= 0xD8) { /* buttons 1-8 */
        uint8_t n = (uint8_t)(code - 0xD1);
        if (n >= MK_BUTTONS) return true;
        uint8_t before = buttons();
        if (pressed) s_buttons |= (uint8_t)(1U << n);
        else s_buttons &= (uint8_t)~(1U << n);
        if (buttons() != before) send(false, false);
    } else if (code >= 0xD9 && code <= 0xDC) { /* wheel up, down, left, right */
        uint8_t bit = (uint8_t)(1U << (code - 0xD9));
        if (pressed) {
            if (!s_wheel) { s_wheel_repeat = 0; s_wheel_at = now; }
            s_wheel |= bit;
            send(false, true);
        } else {
            s_wheel &= (uint8_t)~bit;
        }
    } else if (code == 0xDD) { /* acceleration 0: a toggle of the global slow speed; release: nothing */
        if (pressed) mousekey_slow_toggle(now);
    } else if (code >= 0xDE && code <= 0xDF) { /* acceleration 1-2, while held */
        uint8_t bit = (uint8_t)(1U << (code - 0xDD));
        if (pressed) s_accel |= bit;
        else s_accel &= (uint8_t)~bit;
    }
    return true;
}

static TickType_t lock_check(TickType_t now);

static bool s_mouse_locked;

bool mousekey_has_active(void) { return s_move || s_wheel || s_auto || s_jiggle || s_mouse_locked; }

/* Steps a repeat if due; returns ticks until the next one */
static TickType_t due(bool held, TickType_t now, TickType_t *at, uint16_t *repeat, uint32_t delay_ms,
                      uint32_t interval_ms, bool *step) {
    *step = false;
    if (!held) return portMAX_DELAY;
    if (interval_ms == 0) interval_ms = 1;
    TickType_t wait = pdMS_TO_TICKS(*repeat ? interval_ms : delay_ms);
    TickType_t elapsed = now - *at;
    if (elapsed < wait) return wait - elapsed;
    if (*repeat < UINT16_MAX) (*repeat)++;
    *at = now;
    *step = true;
    return pdMS_TO_TICKS(interval_ms);
}


/* N flashes; locked: no periodic flash in their way, nor for LOCK_PAUSE_MS from their end */
static void blink_then_pause(repeat_blink_t *b, uint8_t n, TickType_t now) {
    repeat_blink_start(b, n, now);
    mousekey_lock_pause(repeat_blink_end(b));
}

static void jiggle_flash(bool tick, bool at_once, TickType_t now) {
    blink_then_pause(&s_jiggle_blink, 2, now);
    s_jiggle_tick = tick;
    s_jiggle_now = at_once;
}

/* A stop (jiggle, a latch or auto click off, the host lost): two blue flashes at once, whatever else is lit */
static void stop_flash(TickType_t now) { jiggle_flash(false, true, now); }

/* Jiggles when due: 1 right and 1 back, buttons unchanged; returns ticks until the next check */
static TickType_t jiggle_check(TickType_t now) {
    if (!s_jiggle) return portMAX_DELAY;
    TickType_t idle = pdMS_TO_TICKS(MK_JIGGLE_IDLE_MS);
    if (s_move || s_wheel || s_auto || s_latched || s_buttons) s_jiggle_at = now; /* busy */
    TickType_t t = now - s_jiggle_at;
    if (t < idle) return idle - t;
    usb_process_mouse(buttons(), 1, 0, 0, 0);
    usb_process_mouse(buttons(), -1, 0, 0, 0);
    s_jiggle_at = now;
    jiggle_flash(true, false, now - pdMS_TO_TICKS(REPEAT_BLINK_HALF_MS)); /* blue at once, no dark first */
    return idle;
}

/* The jiggle key only turns it on (any other key press turns it off): already on, it starts the
 * 30 s again. Either way the jiggle's own pattern once, at once (whatever else is lit), after
 * 100 ms dark as every one-off */
void mousekey_jiggle_on(TickType_t now) {
    s_jiggle = true;
    s_jiggle_at = now;
    jiggle_flash(true, true, now);
}

/* A key press while on (the user is back; app/keyboard_fork.inc checks it is on): off, two blue
 * flashes at once (stopped, as Delete or Esc) */
void mousekey_jiggle_stop(TickType_t now) {
    s_jiggle = false;
    stop_flash(now);
}

void mousekey_jiggle_off(void) {
    s_jiggle = false;
    s_jiggle_blink.n = 0;
}
bool mousekey_jiggling(void) { return s_jiggle; }
void mousekey_activity(TickType_t now) { s_jiggle_at = s_lock_in = now; }
bool mousekey_host_set(bool awake) {
    bool lost = s_host_awake && !awake;
    s_host_awake = awake;
    return lost;
}
bool mousekey_host_awake(void) { return s_host_awake; }

bool mousekey_keeps_awake(void) { return s_jiggle || s_auto; }

void mousekey_repeats_stop(TickType_t now) {
    s_jiggle = false; /* silent, as every automatic stop: the battery warning says why */
    if (s_auto) mousekey_autoclick(0, now);
}

bool mousekey_jiggle_led(TickType_t now, bool busy, bool *blue, bool *orange) {
    TickType_t left;
    if (busy && !s_jiggle_now) s_jiggle_blink.n = 0; /* a jiggle while the LED is taken: not shown */
    if (!repeat_blink(&s_jiggle_blink, now, blue, &left)) return false;
    *orange = s_jiggle_tick && !*blue && now - s_jiggle_blink.at >= pdMS_TO_TICKS(REPEAT_BLINK_HALF_MS);
    return true;
}

static TickType_t jiggle_led_timeout(TickType_t now) {
    TickType_t left = portMAX_DELAY;
    if (s_jiggle_blink.n) (void)repeat_half(now - s_jiggle_blink.at, &left);
    return left;
}

TickType_t mousekey_check_timeouts(TickType_t now) {
    const mousekey_config_t *c = &mousekey_config;
    bool move, wheel;
    /* The cursor: slow is half of each step; with the lock's Fn, twice (standard) or half as
     * often (slow: 1/4). The wheel, whose steps start at 1 count: the same speeds by time, slow 2x
     * apart, slow + Fn 4x; standard + Fn twice each step, as the cursor. */
    uint32_t mv = s_fast && s_slow ? 2U : 1U, wh = s_slow ? (s_fast ? 4U : 2U) : 1U;
    TickType_t a = due(s_move != 0, now, &s_move_at, &s_move_repeat, c->delay, c->interval * mv, &move);
    TickType_t b = due(s_wheel != 0, now, &s_wheel_at, &s_wheel_repeat, c->wheel_delay * wh, c->wheel_interval * wh,
                       &wheel);
    bool was = s_auto_down;
    TickType_t d = auto_phase(now);
    if (move || wheel || s_auto_down != was) send(move, wheel);
    if (b < a) a = b;
    if (d < a) a = d;
    TickType_t j = jiggle_check(now), l = lock_check(now);
    if (l < a) a = l;
    return j < a ? j : a;
}

void mousekey_clear(void) {
    bool held = buttons() != 0;
    s_buttons = s_latched = s_auto = s_move = s_wheel = s_accel = 0;
    s_auto_down = false;
    s_move_repeat = s_wheel_repeat = 0;
    if (held) send(false, false);
}

#include "mousekey_lock.inc" /* the mouse lock (its own file for reading; the same unit) */
