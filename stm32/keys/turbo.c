/* Key turbo: see turbo.h */
#include "turbo.h"

#include "keys.h"
#include "repeat.h"
#include "usb.h"

/* The two rates (the global mouse speed), press rhythm and blue flashes: keys/repeat.h (shared
 * with auto click) */

static uint8_t s_tb_target;      /* HID code repeating, 0: none */
static bool s_tb_down;           /* the turbo has the key down on the host */
static bool s_tb_held;           /* the key held on the keyboard: no turbo presses meanwhile */
static bool s_tb_paused;         /* Cmd, Ctrl or Option held: no presses (Cmd + Q by accident) */
static repeat_t s_tb;           /* the presses' rhythm */
static bool s_tb_armed;
static TickType_t s_tb_armed_at;
static repeat_blink_t s_tb_blink; /* blue flashes, two: Esc, or the arm timing out */

bool turbo_key_ok(uint32_t key) {
    return key >= HID_KEY_A && key <= 0x73U && key != HID_KEY_ESCAPE;
}

static void tb_send(bool down) {
    if (down == s_tb_down) return;
    s_tb_down = down;
    usb_process_key(s_tb_target, down);
}

/* A stop (Esc, the arm cancelled or timed out): blue twice; a key still repeating shows its
 * presses after them */
static void tb_stop_flash(TickType_t now) { repeat_blink_start(&s_tb_blink, 2, now); }


void turbo_arm(TickType_t now) {
    s_tb_armed = !s_tb_armed;
    if (s_tb_armed && s_tb_target) { /* repeating: it stops, choosing as from nothing */
        if (!s_tb_held) tb_send(false);
        s_tb_target = 0;
        s_tb_held = false;
    }
    s_tb_armed_at = now; /* armed: the orange flashes at once and only them */
    s_tb_blink.n = 0;
    if (!s_tb_armed) tb_stop_flash(now); /* the turbo key again: arming cancelled (as the 10 s timeout) */
}

bool turbo_armed(void) { return s_tb_armed; }
uint8_t turbo_target(void) { return s_tb_target; }

void turbo_start(uint8_t keycode, TickType_t now) {
    s_tb_armed = false;
    if (keycode == s_tb_target) return; /* keeps going: phase and LED unchanged */
    if (s_tb_target) tb_send(false);
    s_tb_target = keycode;
    s_tb_held = false;
    repeat_start(&s_tb, now);
}

void turbo_stop(TickType_t now, bool shown) {
    /* not shown: nothing covers the lock's LED */
    if (shown && (s_tb_target || s_tb_armed)) tb_stop_flash(now);
    else s_tb_blink.n = 0;
    if (s_tb_target && !s_tb_held) tb_send(false);
    s_tb_target = 0;
    s_tb_down = s_tb_held = s_tb_armed = false;
}

void turbo_hold(bool held, TickType_t now) {
    if (!s_tb_target || held == s_tb_held) return;
    /* held: let go first, so the key's own press starts from up (a hold-tap held as its hold, SpaceFn
     * as Fn, sends no tap, and a turbo press left down would stick on the host until released) */
    if (held) tb_send(false);
    else repeat_start(&s_tb, now);
    s_tb_held = held;
}

void turbo_pause(bool paused, TickType_t now) {
    if (paused == s_tb_paused) return;
    s_tb_paused = paused;
    if (paused) {
        if (s_tb_target && !s_tb_held) tb_send(false);
    } else {
        repeat_start(&s_tb, now); /* from the release, starting with a press */
    }
}

bool turbo_has_active(void) { return s_tb_target || s_tb_armed; }

TickType_t turbo_check_timeouts(TickType_t now) {
    TickType_t next = portMAX_DELAY;
    if (s_tb_armed) {
        TickType_t arm = pdMS_TO_TICKS(TURBO_ARM_MS), t = now - s_tb_armed_at;
        if (t >= arm) { /* left alone: back to what it was doing, two blue flashes (a stop, as Esc) */
            s_tb_armed = false;
            tb_stop_flash(now);
        } else {
            next = arm - t;
        }
    }
    if (!s_tb_target || s_tb_held || s_tb_paused) return next;
    TickType_t edge;
    tb_send(repeat_step(&s_tb, now, &edge));
    return edge < next ? edge : next;
}

/* True while the turbo owns both LEDs; *left (always set): ticks to its next change */
static bool tb_led_at(TickType_t now, bool *blue, bool *orange, TickType_t *left) {
    *blue = *orange = false;
    *left = portMAX_DELAY;
    if (repeat_blink(&s_tb_blink, now, blue, left)) return true; /* Esc or the arm timing out: blue twice */
    if (s_tb_armed) {
        /* orange 100 ms on / off, lit first, on and on (nothing else while waiting) */
        *orange = !repeat_half(now - s_tb_armed_at, left);
        return true;
    }
    if (!s_tb_target) return false;
    /* repeating: orange for the first 10 ms of each press, nothing else (dark while held or paused) */
    if (s_tb_held || s_tb_paused) return true;
    *orange = repeat_lit(&s_tb, now, left);
    return true;
}

bool turbo_led(TickType_t now, bool *blue, bool *orange) {
    TickType_t left;
    return tb_led_at(now, blue, orange, &left);
}

TickType_t turbo_led_timeout(TickType_t now) {
    bool blue, orange;
    TickType_t left;
    tb_led_at(now, &blue, &orange, &left); /* the next edge */
    return left;
}

void turbo_reset(void) {
    s_tb_paused = false;
    s_tb_target = 0;
    s_tb_down = s_tb_held = s_tb_armed = false;
    s_tb_blink.n = 0;
}
