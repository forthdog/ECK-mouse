/* Mouse keys (stm32/keys/mousekey.c): 1-count press, repeats and acceleration, diagonals, wheel,
 * buttons, ACCEL keys, clear. Reports are recorded through a usb_process_mouse() stub. */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "FreeRTOS.h"
#include "keys.h"
#include "mousekey.h"
#include "lock_leds_compat.h"
#include "mono_time.h"

/* Inputs only move forward in time within a test (mono_time.h; LED reads may look back); reset() starts the clock over */
#define mousekey_process(k, p, t) mousekey_process((k), (p), MONO(t))
#define mousekey_check_timeouts(t) mousekey_check_timeouts(MONO(t))
#define mousekey_jiggle_on(t) mousekey_jiggle_on(MONO(t))
#define mousekey_jiggle_stop(t) mousekey_jiggle_stop(MONO(t))
#define mousekey_activity(t) mousekey_activity(MONO(t))
#define mousekey_repeats_stop(t) mousekey_repeats_stop(MONO(t))
#define mousekey_lock_set(o, t) mousekey_lock_set((o), MONO(t))
#define mousekey_lock_warn(d, t) mousekey_lock_warn((d), MONO(t))
#define mousekey_latch_start(b, t) mousekey_latch_start((b), MONO(t))
#define mousekey_lock_free(t) mousekey_lock_free(MONO(t))
#define mousekey_autoclick(b, t) mousekey_autoclick((b), MONO(t))
#define mousekey_autoclick_pause(p, t) mousekey_autoclick_pause((p), MONO(t))
#define mousekey_slow_toggle(t) mousekey_slow_toggle(MONO(t))

TickType_t g_mock_ticks;

typedef struct {
    uint8_t buttons;
    int8_t x, y, v, h;
} report_t;
static report_t reports[256];
static unsigned n_reports;

void usb_process_mouse(uint8_t buttons, int8_t x, int8_t y, int8_t wheel, int8_t pan) {
    assert(n_reports < sizeof(reports) / sizeof(reports[0]));
    reports[n_reports++] = (report_t){buttons, x, y, wheel, pan};
}

static const report_t *last(void) { return n_reports ? &reports[n_reports - 1] : NULL; }

static void reset(void) {
    mono_reset();
    mousekey_config_defaults(&mousekey_config);
    mousekey_clear();
    if (mousekey_locked()) mousekey_lock_set(false, 0);
    mousekey_speed_reset(); /* standard, as at start-up */
    n_reports = 0;
}

static void press(uint32_t k, TickType_t t) { assert(mousekey_process(k, true, t)); }
static void release(uint32_t k, TickType_t t) { assert(mousekey_process(k, false, t)); }

/* Runs the timer from t0 to t1 the way keyboard_check does: wake when the returned wait ends. */
static TickType_t run(TickType_t t0, TickType_t t1) {
    TickType_t t = t0;
    while (t <= t1) {
        TickType_t wait = mousekey_check_timeouts(t);
        if (wait == portMAX_DELAY) break;
        assert(wait >= 1);
        t += wait;
    }
    return t;
}

static void test_not_mouse(void) {
    reset();
    assert(!mousekey_process(K_A, true, 0));
    assert(!mousekey_process(MO(1), true, 0));
    assert(!mousekey_process(CONSUMER_MUTE, true, 0));
    assert(n_reports == 0 && !mousekey_has_active());
    puts("  other keys are not mouse keys");
}

static void test_move_and_accelerate(void) {
    reset();
    press(K_MS_RIGHT, 1000);
    assert(n_reports == 1 && last()->x == 1 && last()->y == 0); /* moves at once: a 1-count nudge */
    assert(mousekey_has_active());
    assert(mousekey_check_timeouts(1000) == 10);                /* first repeat after the delay */
    assert(mousekey_check_timeouts(1009) == 1 && n_reports == 1);
    assert(mousekey_check_timeouts(1010) == 20 && n_reports == 2);
    assert(last()->x == 8);                                     /* first repeat: move_delta */
    run(1010, 1010 + 20 * 40);
    assert(last()->x == 80);                                    /* top speed: 8 x 10 */
    int8_t prev = 0;
    for (unsigned i = 1; i < n_reports; i++) {                  /* speeds up, never slows */
        assert(reports[i].x >= prev);
        prev = reports[i].x;
    }
    release(K_MS_RIGHT, 2000);
    assert(!mousekey_has_active() && mousekey_check_timeouts(2000) == portMAX_DELAY);

    reset(); /* a new press starts slow again */
    press(K_MS_LEFT, 3000);
    assert(last()->x == -1);

    reset(); /* a tap shorter than the delay: exactly 1 count */
    mousekey_config.delay = 150;
    press(K_MS_RIGHT, 4000);
    assert(mousekey_check_timeouts(4000) == 150 && mousekey_check_timeouts(4100) == 50);
    release(K_MS_RIGHT, 4120);
    assert(mousekey_check_timeouts(4200) == portMAX_DELAY);
    assert(n_reports == 1 && last()->x == 1);
    puts("  cursor: 1-count press, delay, interval, acceleration to top speed; a short tap nudges 1");
}

static void test_directions(void) {
    reset();
    press(K_MS_UP, 0);
    assert(last()->y == -1 && last()->x == 0); /* HID: up is negative Y */
    press(K_MS_RIGHT, 1);
    assert(last()->x == 1 && last()->y == -1); /* diagonal nudge: never scaled to 0 */
    mousekey_check_timeouts(10);
    assert(last()->x == 5 && last()->y == -5); /* diagonal repeat: 8 / sqrt 2 */
    press(K_MS_DOWN, 11);                      /* up and down cancel */
    assert(last()->y == 0 && last()->x == 8);
    release(K_MS_UP, 12);
    release(K_MS_RIGHT, 12);
    assert(mousekey_has_active());
    release(K_MS_DOWN, 13);
    assert(!mousekey_has_active());
    puts("  directions: up negative, diagonal scaled, opposites cancel");
}

static void test_buttons(void) {
    reset();
    press(K_MS_BTN1, 0);
    assert(n_reports == 1 && last()->buttons == 0x01 && last()->x == 0);
    press(K_MS_BTN2, 0);
    assert(last()->buttons == 0x03);
    press(K_MS_RIGHT, 5); /* drag: movement carries the held buttons */
    assert(last()->buttons == 0x03 && last()->x == 1);
    release(K_MS_RIGHT, 6);
    release(K_MS_BTN1, 7);
    assert(last()->buttons == 0x02 && last()->x == 0);
    release(K_MS_BTN2, 8);
    assert(last()->buttons == 0);
    press(K_MS_BTN5, 9);
    assert(last()->buttons == 0x10);
    release(K_MS_BTN5, 9);
    unsigned n = n_reports;
    press(K_MS_BTN6, 10); /* beyond the report's five buttons: taken, no report */
    release(K_MS_BTN6, 10);
    press(K_MS_BTN8, 10);
    assert(n_reports == n);
    assert(!mousekey_has_active()); /* buttons alone need no timer */
    puts("  buttons: bits 1-5, drag, BTN6-8 ignored");
}

static void test_wheel(void) {
    reset();
    press(K_MS_WH_UP, 0);
    assert(n_reports == 1 && last()->v == 1 && last()->x == 0); /* HID wheel: up is positive */
    assert(mousekey_check_timeouts(0) == 10);
    assert(mousekey_check_timeouts(10) == 80 && last()->v == 1); /* the first rate: every 80 ms */
    TickType_t t = run(11, 10 + 1600);            /* half the ramp (40 x 80 = 3200 ms): rate x4.5 */
    TickType_t w = mousekey_check_timeouts(t);
    assert(w >= 16 && w <= 19);                   /* 80 / 4.5 = 17.8 */
    t = run(t + 1, 10 + 3200 + 100);
    assert(mousekey_check_timeouts(t) == 10);     /* the top: 80 / 8 */
    for (unsigned i = 0; i < n_reports; i++) assert(reports[i].v == 1); /* every report 1 count */
    assert(n_reports > 150 && n_reports < 220);   /* ~ 1 + 3.2 s x (12.5 + 100) / 2 + 10 */
    release(K_MS_WH_UP, 5000);
    assert(!mousekey_has_active());
    press(K_MS_WH_DOWN, 6000);
    assert(last()->v == -1);
    release(K_MS_WH_DOWN, 6000);
    press(K_MS_WH_LEFT, 7000);
    assert(last()->h == -1 && last()->v == 0);
    release(K_MS_WH_LEFT, 7000);
    press(K_MS_WH_RIGHT, 7000);
    assert(last()->h == 1);
    puts("  wheel: up positive, pan left/right, own delay; 1 count per report, the rate ramps up");
}

static void test_cursor_and_wheel_together(void) {
    reset();
    press(K_MS_DOWN, 0);
    press(K_MS_WH_DOWN, 0);
    unsigned n = n_reports;
    mousekey_check_timeouts(10); /* both due: one report carries both */
    assert(n_reports == n + 1 && last()->y == 8 && last()->v == -1);
    TickType_t wait = mousekey_check_timeouts(11);
    assert(wait == 19); /* the cursor's interval comes first */
    puts("  cursor and wheel share one report when both are due");
}

static void test_accel_keys(void) {
    reset();
    assert(!mousekey_slow()); /* standard at start-up */
    press(K_MS_ACCEL0, 0);    /* a toggle: slow */
    assert(n_reports == 0 && mousekey_slow());
    release(K_MS_ACCEL0, 0);  /* the release changes nothing */
    assert(mousekey_slow());
    press(K_MS_RIGHT, 0);
    assert(last()->x == 1); /* slow: the press is still a 1-count nudge */
    mousekey_check_timeouts(10);
    assert(last()->x == 5); /* first repeat: 2/3 of move_delta (8): 5, 2/6 carried */
    run(10, 10 + 20 * 40);
    assert(reports[n_reports - 1].x + reports[n_reports - 2].x + reports[n_reports - 3].x == 160); /* ...and of top (80): 53.3 on average */
    release(K_MS_RIGHT, 1000);
    press(K_MS_RIGHT, 1000);
    press(K_MS_ACCEL0, 1001); /* toggled back: standard */
    release(K_MS_ACCEL0, 1001);
    assert(!mousekey_slow());
    assert(last()->x == 1);
    press(K_MS_ACCEL1, 1001);
    mousekey_check_timeouts(1010);
    assert(last()->x == 40);
    release(K_MS_ACCEL1, 1011);
    press(K_MS_ACCEL2, 1011);
    mousekey_check_timeouts(1030);
    assert(last()->x == 80);
    release(K_MS_ACCEL2, 1031);
    release(K_MS_RIGHT, 1031);
    press(K_MS_ACCEL2, 1500); /* held at the press: full speed from the press on, no nudge */
    press(K_MS_UP, 1500);
    assert(last()->y == -80);
    release(K_MS_UP, 1500);
    release(K_MS_ACCEL2, 1500);
    press(K_MS_ACCEL0, 2000); /* the wheel too: 2/3 of the rate, the same delay and ramp time */
    release(K_MS_ACCEL0, 2000);
    n_reports = 0;
    press(K_MS_WH_UP, 2000);
    assert(last()->v == 1 && mousekey_check_timeouts(2000) == 10);
    assert(mousekey_check_timeouts(2010) == 120 && last()->v == 1); /* 80 x 3/2 */
    TickType_t t = run(2011, 2010 + 3200 + 100);
    assert(mousekey_check_timeouts(t) == 15 && last()->v == 1);     /* the top: 10 x 3/2 */
    release(K_MS_WH_UP, 17000);
    press(K_MS_ACCEL0, 17000);
    release(K_MS_ACCEL0, 17000);
    assert(!mousekey_slow());
    puts("  ACCEL0: a global toggle, same acceleration at half (the wheel: 2/3 the rate, same ramp time); ACCEL1/2: half, full speed while held");
}

static void test_clear(void) {
    reset();
    press(K_MS_BTN1, 0);
    press(K_MS_UP, 0);
    press(K_MS_WH_UP, 0);
    press(K_MS_ACCEL2, 0);
    unsigned n = n_reports;
    mousekey_clear();
    assert(n_reports == n + 1 && last()->buttons == 0 && last()->x == 0 && last()->y == 0 && last()->v == 0);
    assert(!mousekey_has_active());
    mousekey_clear(); /* nothing held: no report */
    assert(n_reports == n + 1);
    press(K_MS_RIGHT, 100);
    assert(last()->x == 1); /* ACCEL2 was cleared too (held, the press would be top speed) */
    puts("  clear releases buttons and stops movement");
}

/* Vial's QMK settings 9-17 change the speeds at once: here about half QMK's speed */
static void test_config(void) {
    reset();
    mousekey_config.move_delta = 4;
    mousekey_config.max_speed = 8;
    mousekey_config.time_to_max = 50;
    mousekey_config.delay = 100;
    mousekey_config.interval = 16;
    press(K_MS_RIGHT, 0);
    assert(last()->x == 1);
    assert(mousekey_check_timeouts(0) == 100);
    assert(mousekey_check_timeouts(100) == 16 && last()->x == 4);
    run(100, 100 + 16 * 60);
    assert(last()->x == 32); /* 4 x 8 */
    release(K_MS_RIGHT, 2000);

    mousekey_config.wheel_max_speed = 3;
    mousekey_config.wheel_time_to_max = 0; /* no ramp: top speed from the first repeat */
    mousekey_config.wheel_delay = 50;
    mousekey_config.wheel_interval = 0;    /* counts as 1 ms, never a busy loop */
    press(K_MS_WH_DOWN, 3000);
    assert(last()->v == -1);
    assert(mousekey_check_timeouts(3000) == 50);
    assert(mousekey_check_timeouts(3050) == 1 && last()->v == -1); /* the top rate at once: 1 count, 1 ms */
    release(K_MS_WH_DOWN, 3051);

    mousekey_config.move_delta = 0; /* zero step or speed: still moves */
    mousekey_config.max_speed = 0;
    press(K_MS_UP, 4000);
    assert(last()->y == -1);
    release(K_MS_UP, 4000);
    mousekey_config.move_delta = 1000; /* clamped to the report's range */
    mousekey_config.max_speed = 1000;
    press(K_MS_DOWN, 5000);
    assert(last()->y == 1);
    mousekey_check_timeouts(6000);
    assert(last()->y == 127);
    release(K_MS_DOWN, 6000);
    puts("  settings: step, speed, ramp, delay and interval apply at once; extremes are safe");
}

/* Lock LED: orange 500 ms, then (500 ms later) a 100 ms flash every 1.5 s; Delete ending a latch or auto click: blue
 * twice (100 ms on / off); unlock: blue 500 ms. Following the returned timeouts (as keyboard_check
 * does) visits every edge. */
static void test_lock_led(void) {
    reset();
    bool on, blue;
    assert(!mousekey_locked() && !mousekey_lock_led(0, &on));
    assert(mousekey_lock_led_timeout(0) == portMAX_DELAY);
    TickType_t t0 = 1000;
    mousekey_lock_set(true, t0);
    assert(mousekey_locked());
    int edges = 0; bool prev = false; TickType_t lit = 0;
    for (TickType_t t = t0; t <= t0 + 500 + 2 * 1500; t += mousekey_lock_led_timeout(t)) {
        assert(mousekey_lock_led(t, &on));
        if (on != prev) edges++;
        if (on) lit += mousekey_lock_led_timeout(t);
        prev = on;
    }
    assert(edges == 6);           /* orange 500 ms (2 edges) + 2 periodic flashes (4 edges) */
    assert(lit == 500 + 2 * 100);
    mousekey_lock_set(false, 5600); /* again: LED reads only move forward (the flash's start does) */
    t0 = 6000;
    mousekey_lock_set(true, t0);
    assert(mousekey_lock_led(t0, &on) && on && mousekey_lock_led(t0 + 499, &on) && on); /* orange 500 ms */
    assert(mousekey_lock_led_blue(t0, &blue) && !blue && mousekey_lock_led_blue(t0 + 499, &blue) && !blue);
    assert(mousekey_lock_led_timeout(t0) == 500 && mousekey_lock_led_timeout(t0 + 300) == 200);
    assert(!mousekey_lock_led_blue(t0 + 500, &blue)); /* sequence over: blue is the board's again */
    /* the speed right after the orange, 500 ms dark between (claude.130); then every 1.5 s (claude.129) */
    assert(mousekey_lock_led(t0 + 500, &on) && !on && mousekey_lock_led_timeout(t0 + 500) == 500);
    assert(mousekey_lock_led(t0 + 999, &on) && !on && mousekey_lock_led(t0 + 1000, &on) && on && mousekey_lock_led(t0 + 1100, &on) && !on);
    assert(mousekey_lock_led(t0 + 2499, &on) && !on && mousekey_lock_led(t0 + 2500, &on) && on);
    assert(!mousekey_lock_led_blue(t0 + 2500, &blue));
    mousekey_latch(K_MS_BTN1); /* latched: 300 ms every 1 s (claude.109) */
    assert(mousekey_lock_led(t0 + 3000, &on) && !on && mousekey_lock_led_timeout(t0 + 3000) == 500);
    assert(mousekey_lock_led(t0 + 3500, &on) && on && mousekey_lock_led_timeout(t0 + 3500) == 300);
    assert(mousekey_lock_led(t0 + 3799, &on) && on && mousekey_lock_led(t0 + 3800, &on) && !on);

    /* Delete: ends the latch, still locked; blue off, on, off, on (100 ms each, dark first), orange dark */
    TickType_t f = 10000;
    mousekey_activity(f); /* Delete is a key press */
    mousekey_lock_free(f);
    assert(!mousekey_latched() && mousekey_locked());
    for (TickType_t k = 0; k < 4; k++) {
        TickType_t t = f + 100 * k;
        assert(mousekey_lock_led_blue(t, &blue) && blue == (k % 2 == 1));
        assert(mousekey_lock_led_blue(t + 99, &blue) && blue == (k % 2 == 1));
        assert(mousekey_lock_led(t, &on) && !on);
        assert(mousekey_lock_led_timeout(t) == 100 && mousekey_lock_led_timeout(t + 30) == 70);
    }
    assert(!mousekey_lock_led_blue(f + 400, &blue)); /* over: the lock's own pattern again */
    /* then 1 s without the periodic flash (from 10400; claude.111, was 2 s); one at once at its end */
    assert(mousekey_lock_led(f + 900, &on) && !on && mousekey_lock_led_timeout(f + 900) == 500);
    assert(mousekey_lock_led(f + 1399, &on) && !on && mousekey_lock_led(f + 1400, &on) && on);
    assert(mousekey_lock_led(f + 1525, &on) && !on);
    mousekey_lock_free(13000); /* nothing latched or clicking: no flashes */
    assert(!mousekey_lock_led_blue(13000, &blue));
    mousekey_autoclick(K_MS_BTN1, 13100); /* auto click: Delete stops it, the same two flashes */
    mousekey_activity(13200);
    mousekey_lock_free(13200);
    assert(!mousekey_autoclicking() && mousekey_locked());
    assert(mousekey_lock_led_blue(13200, &blue) && !blue && mousekey_lock_led_blue(13300, &blue) && blue);
    assert(mousekey_lock_led_blue(13400, &blue) && !blue && mousekey_lock_led_blue(13500, &blue) && blue);
    assert(!mousekey_lock_led_blue(13600, &blue));
    assert(mousekey_lock_led(14599, &on) && !on && mousekey_lock_led(14600, &on) && on); /* 1 s after them */

    mousekey_lock_set(false, 16000);
    assert(!mousekey_locked());
    assert(mousekey_lock_led(16000, &on) && !on && mousekey_lock_led_blue(16000, &blue) && blue);
    assert(mousekey_lock_led_timeout(16000) == 500);
    assert(mousekey_lock_led(16499, &on) && !on && mousekey_lock_led_blue(16499, &blue) && blue);
    assert(mousekey_lock_led_timeout(16499) == 1);
    assert(mousekey_lock_led(16500, &on) == false && !mousekey_lock_led_blue(16500, &blue)); /* done: dark */
    assert(mousekey_lock_led_timeout(16500) == portMAX_DELAY);
    puts("  lock LED: orange 500 ms, the speed at once, a flash every 1.5 s, Delete blue x2, blue 500 ms on unlock");
}

/* The global slow speed in the lock: toggled at once with its pattern; lock and unlock keep it. */
static void test_lock_slow(void) {
    reset();
    bool on;
    mousekey_lock_set(true, 10000);
    assert(!mousekey_slow());
    mousekey_slow_toggle(12000);
    assert(mousekey_slow());
    /* the new speed at once (off, on, off, on), then 1 s dark (claude.111), then the 1.5 s period from there */
    assert(mousekey_lock_led(12000, &on) && !on);
    assert(mousekey_lock_led(12150, &on) && on);
    assert(mousekey_lock_led(12250, &on) && !on);
    assert(mousekey_lock_led(12350, &on) && on);
    assert(mousekey_lock_led(12400, &on) && !on && mousekey_lock_led_timeout(12400) == 1000);
    press(K_MS_RIGHT, 12500);
    assert(last()->x == 1); /* slow: the 1-count press */
    mousekey_check_timeouts(12510);
    assert(last()->x == 5); /* then 2/3 of move_delta (8): 5 */
    release(K_MS_RIGHT, 12600);
    assert(mousekey_lock_led(13399, &on) && !on);
    assert(mousekey_lock_led(13400, &on) && on);
    assert(mousekey_lock_led(13550, &on) && !on && mousekey_lock_led(13650, &on) && on);
    mousekey_activity(14800); /* a key press */
    assert(mousekey_lock_led(15500, &on) && !on);
    int edges = 0; bool prev = false;
    for (TickType_t t = 14800; t <= 14800 + 1500; t += mousekey_lock_led_timeout(t)) {
        assert(mousekey_lock_led(t, &on));
        if (on != prev) edges++;
        prev = on;
    }
    assert(edges == 4); /* one period: two flashes */

    mousekey_activity(17000); /* the toggle is a key press */
    mousekey_slow_toggle(17000); /* again: normal speed, one flash at once, the next 1 s after it */
    assert(!mousekey_slow());
    assert(mousekey_lock_led(17000, &on) && !on && mousekey_lock_led(17150, &on) && on);
    assert(mousekey_lock_led(17250, &on) && !on && mousekey_lock_led(18199, &on) && !on);
    assert(mousekey_lock_led(18200, &on) && on);
    assert(mousekey_lock_led(18350, &on) && !on && mousekey_lock_led(18450, &on) && !on);

    mousekey_slow_toggle(20000);
    mousekey_lock_set(false, 21000); /* unlock keeps slow (global), and a new lock starts slow */
    assert(mousekey_slow());
    mousekey_lock_set(true, 22000);
    assert(mousekey_slow());
    press(K_MS_RIGHT, 22000);
    mousekey_check_timeouts(22010);
    assert(last()->x == 5); /* slow: 2/3 of move_delta (8) */
    release(K_MS_RIGHT, 22020);
    mousekey_lock_set(false, 23000);
    puts("  lock slow: the global toggle, its flashes at once then 1 s dark, kept across lock and unlock");
}

/* A toggle outside the lock shows the new speed once: two flashes slow, one standard; no repeat. */
/* Slow with a 1-count step: 2/3 of a count, carried (0, 1, 1, 0, 1, 1...), same timing as standard */
static void test_slow_fraction(void) {
    reset();
    mousekey_config.move_delta = 1;
    mousekey_config.max_speed = 10;
    mousekey_config.time_to_max = 30;
    mousekey_slow_toggle(0);
    press(K_MS_RIGHT, 0);
    assert(last()->x == 1);                       /* the press: 1 in every mode */
    unsigned before = n_reports;
    assert(mousekey_check_timeouts(10) == 20 && n_reports == before); /* 2/3: nothing sent */
    mousekey_check_timeouts(30);
    assert(n_reports == before + 1 && last()->x == 1); /* 4/3: 1 */
    mousekey_check_timeouts(50);
    assert(n_reports == before + 2 && last()->x == 1); /* 1/3 + 2/3: 1 */
    mousekey_check_timeouts(70);
    assert(n_reports == before + 2);                   /* 2/3 again: nothing */
    run(71, 10 + 20 * 31);                        /* the top (10) at the 30th repeat, as standard */
    assert(reports[n_reports - 1].x + reports[n_reports - 2].x + reports[n_reports - 3].x == 20); /* 2/3 of 10 */
    release(K_MS_RIGHT, 1000);
    reset();
    puts("  slow, 1-count step: 2/3 of a count carried (0, 1, 1), standard's timing and ramp");
}

static void test_slow_held_led(void) {
    reset();
    bool on;
    assert(!mousekey_lock_led(20000, &on) && mousekey_lock_led_timeout(20000) == portMAX_DELAY);
    press(K_MS_ACCEL0, 20000); /* slow */
    assert(mousekey_lock_led(20000, &on) && !on); /* dark first */
    assert(mousekey_lock_led(20130, &on) && on);
    assert(mousekey_lock_led(20260, &on) && !on && mousekey_lock_led(20360, &on) && on);
    assert(!mousekey_lock_led(20400, &on)); /* over: dark, nothing to wake for */
    assert(mousekey_lock_led_timeout(20400) == portMAX_DELAY);
    release(K_MS_ACCEL0, 20500);
    assert(!mousekey_lock_led(22000, &on)); /* no reminder outside the lock */
    press(K_MS_ACCEL0, 23000); /* standard: one flash */
    release(K_MS_ACCEL0, 23000);
    assert(mousekey_lock_led(23000, &on) && !on);
    assert(mousekey_lock_led(23150, &on) && on && !mousekey_lock_led(23200, &on)); /* 100 off, 100 on */
    /* a lock started meanwhile ends the one-off pattern: the lock's sequence shows */
    press(K_MS_ACCEL0, 24000);
    mousekey_lock_set(true, 24050);
    assert(mousekey_lock_led(24050, &on) && on && mousekey_slow());
    mousekey_lock_set(false, 26000);
    puts("  toggle outside the lock: the new speed once, no reminder");
}

/* Auto click: one click per period from the start, down for half of it; standard (start-up) 28
 * per second, slow (Fn+A) 12; a slow toggle restarts it with a press; stopping lifts the button */
static void test_autoclick(void) {
    reset();
    assert(!mousekey_slow() && !mousekey_autoclicking());
    mousekey_autoclick(K_MS_BTN1, 1000);
    assert(mousekey_autoclicking() == K_MS_BTN1 && mousekey_has_active());
    assert(n_reports == 1 && last()->buttons == 0x01);
    TickType_t t = 1000, at[64];
    unsigned n = 0;
    while (t < 2000) { /* 28 per second: down at 1000, 1036, ..., up 18 ms after each; ends up (1990) */
        unsigned before = n_reports;
        TickType_t wait = mousekey_check_timeouts(t);
        if (n_reports != before) { assert(n < 64); at[n++] = t; }
        t += wait;
    }
    assert(n == 55 && n_reports == 56);
    for (unsigned i = 0; i < n; i++) {
        TickType_t want = 1000 + (i + 1) / 2 * 36 + (i % 2 == 0 ? 18 : 0);
        assert(at[i] == want && reports[i + 1].buttons == (i % 2 ? 0x01 : 0x00));
    }
    /* Fn+A (slow) while up: a click at once, then 12 per second, 42 ms down, 42 up */
    assert(last()->buttons == 0x00);
    mousekey_slow_toggle(3010); /* the next check (keyboard_check, at once) restarts it */
    assert(mousekey_slow() && mousekey_check_timeouts(3010) == 42 && last()->buttons == 0x01);
    assert(mousekey_check_timeouts(3052) == 42 && last()->buttons == 0x00);
    assert(mousekey_check_timeouts(3094) == 42 && last()->buttons == 0x01);
    /* back to standard while down: still down, 18 ms from the toggle */
    unsigned r = n_reports;
    mousekey_slow_toggle(3120);
    assert(!mousekey_slow() && mousekey_check_timeouts(3120) == 18 && n_reports == r);
    assert(mousekey_check_timeouts(3138) == 18 && last()->buttons == 0x00);
    mousekey_autoclick(0, 3150); /* stop while up: nothing to send */
    r = n_reports;
    assert(!mousekey_autoclicking() && !mousekey_has_active() && n_reports == r);
    mousekey_lock_set(true, 61000);
    mousekey_autoclick(K_MS_BTN2, 62000); /* unlocking stops it, lifting the button */
    assert(last()->buttons == 0x02);
    mousekey_lock_set(false, 62005);
    assert(!mousekey_autoclicking() && last()->buttons == 0x00);
    puts("  auto click: standard 28 per second (18/18 ms), slow 12 (42/42), Fn+A restarts it, stop");
}

/* Walks the LED from t0 to t1, returning the lit spans as (start, length) pairs */
static unsigned led_spans(TickType_t t0, TickType_t t1, TickType_t *spans, unsigned max) {
    unsigned n = 0;
    bool prev = false;
    for (TickType_t t = t0; t < t1; t += mousekey_lock_led_timeout(t)) {
        bool on;
        assert(mousekey_lock_led(t, &on));
        if (on && !prev) { assert(n < max); spans[2 * n] = t - t0; spans[2 * n + 1] = 0; n++; }
        if (on) spans[2 * n - 1] += mousekey_lock_led_timeout(t);
        prev = on;
    }
    return n;
}

/* Auto click's LED: orange for the first 10 ms of each click, blue dark, nothing else (no periodic
 * flash, no slow toggle flashes, no warning); stopped: 1 s dark, then the lock's own pattern */
static void test_autoclick_led(void) {
    reset();
    mousekey_lock_set(true, 0); /* past the lock's sequence from 1000 on */
    mousekey_lock_leds_t l;
    mousekey_autoclick(K_MS_BTN1, 1000);
    for (int pass = 0; pass < 2; pass++) {
        if (pass) mousekey_slow_toggle(5000); /* slow: the same, 42 ms; its flashes not shown */
        TickType_t t = pass ? 5000 : 1000, end = t + 4000;
        unsigned lit = 0;
        while (t < end) {
            if (n_reports > 200) { reports[0] = *last(); n_reports = 1; } /* keep only the last */
            bool was = last()->buttons == 0x01;
            TickType_t wait = mousekey_check_timeouts(t);
            bool down = last()->buttons == 0x01;
            assert(mousekey_lock_leds(t, &l) && l.orange_shown && l.blue_shown && !l.blue);
            if (down && !was) assert(l.orange && l.left == 10); /* each click: lit 10 ms */
            if (!down) assert(!l.orange);
            if (l.orange) lit++;
            t += wait < l.left ? wait : l.left;
        }
        assert(lit == (pass ? 48U : 112U)); /* 4 s: 112 clicks every 36 ms, 48 every 84 */
    }
    /* an ignored key held: no steady orange, the clicks still show */
    mousekey_lock_warn(true, 9032); /* a click: 5000 + 48 x 84 */
    mousekey_check_timeouts(9032);
    assert(mousekey_lock_leds(9032, &l) && l.orange && l.left == 10);
    assert(mousekey_lock_leds(9042, &l) && !l.orange && !l.blue && l.left == 74);
    mousekey_lock_warn(false, 9100);
    /* paused (Cmd held): dark */
    mousekey_autoclick_pause(true, 9200);
    assert(mousekey_lock_leds(9200, &l) && !l.orange && !l.blue && l.blue_shown);
    mousekey_autoclick_pause(false, 9300);
    mousekey_slow_toggle(9300);
    mousekey_autoclick(0, 10100); /* stopped: 1 s dark, then the lock's own pattern every 1.5 s */
    TickType_t sp[32];
    unsigned n = led_spans(10100, 22200, sp, 16);
    assert(n == 8 && sp[0] == 1000 && sp[1] == 100 && sp[2] == 2500 && sp[14] == 11500); /* 1 s pause (claude.111) */
    mousekey_lock_set(false, 22300);
    puts("  auto click LED: orange for the first 10 ms of each click (every 36 / 84 ms), else dark; stopped: the lock's pattern after 1 s");
}

/* Jiggle: after 30 s without input, 1 right and 1 back (buttons kept); input, held keys, auto click
 * and a sleeping host put it off; blue flashes: three on, two off, one per jiggle */
static bool jiggle_orange; /* the last call's orange */
static bool mousekey_jiggle_led_t(TickType_t now, bool *on) { return mousekey_jiggle_led(now, false, on, &jiggle_orange); }
static bool mousekey_jiggle_led_b(TickType_t now, bool busy, bool *on) {
    return mousekey_jiggle_led(now, busy, on, &jiggle_orange);
}

static void test_jiggle(void) {
    reset();
    bool on;
    assert(!mousekey_jiggling() && !mousekey_has_active());
    mousekey_jiggle_on(1000);
    assert(mousekey_jiggling() && mousekey_has_active());
    /* the jiggle key: dark 100, then a jiggle's blue / orange / blue once */
    assert(mousekey_jiggle_led_t(1000, &on) && !on && !jiggle_orange);
    assert(mousekey_jiggle_led_t(1100, &on) && on && !jiggle_orange);
    assert(mousekey_jiggle_led_t(1200, &on) && !on && jiggle_orange);
    assert(mousekey_jiggle_led_t(1300, &on) && on && !jiggle_orange);
    assert(mousekey_jiggle_led_t(1399, &on) && on && !jiggle_orange);
    assert(!mousekey_jiggle_led_t(1400, &on));
    assert(mousekey_check_timeouts(1600) == 29400 && n_reports == 0);
    assert(mousekey_check_timeouts(30999) == 1 && n_reports == 0);
    assert(mousekey_check_timeouts(31000) == 30000 && n_reports == 2);
    assert(reports[0].x == 1 && reports[1].x == -1 && reports[0].y == 0 && reports[1].buttons == 0);
    /* each jiggle: blue 100 ms, orange 100 ms, blue 100 ms, then done */
    assert(mousekey_jiggle_led_t(31000, &on) && on && !jiggle_orange && mousekey_lock_led_timeout(31000) == 100);
    assert(mousekey_jiggle_led_t(31099, &on) && on && !jiggle_orange);
    assert(mousekey_jiggle_led_t(31100, &on) && !on && jiggle_orange && mousekey_lock_led_timeout(31150) == 50);
    assert(mousekey_jiggle_led_t(31199, &on) && !on && jiggle_orange);
    assert(mousekey_jiggle_led_t(31200, &on) && on && !jiggle_orange);
    assert(mousekey_jiggle_led_t(31299, &on) && on && !jiggle_orange);
    assert(!mousekey_jiggle_led_t(31300, &on));
    mousekey_jiggle_on(32000); /* on again: stays on, the pattern again at once, even with the LED busy */
    assert(mousekey_jiggling());
    assert(mousekey_jiggle_led_b(32000, true, &on) && !on && !jiggle_orange);
    assert(mousekey_jiggle_led_b(32100, true, &on) && on && !jiggle_orange);
    assert(mousekey_jiggle_led_b(32200, true, &on) && !on && jiggle_orange);
    assert(mousekey_jiggle_led_b(32300, true, &on) && on && !jiggle_orange);
    assert(!mousekey_jiggle_led_b(32400, true, &on) && !mousekey_jiggle_led_b(32400, false, &on));
    n_reports = 0;
    press(K_MS_BTN1, 40000); /* input: waits 30 s from it; a held button too */
    release(K_MS_BTN1, 40010);
    n_reports = 0;
    assert(mousekey_check_timeouts(61000) == 9010 && n_reports == 0);
    mousekey_activity(65000); /* a key press */
    assert(mousekey_check_timeouts(70010) == 24990 && n_reports == 0);
    mousekey_host_lost(95000); /* the host gone: jiggle off, blue twice at once (even when busy) */
    assert(!mousekey_jiggling() && n_reports == 0);
    assert(mousekey_jiggle_led_b(95150, true, &on) && on);
    mousekey_jiggle_on(95000); /* on again, once a host is back */
    assert(mousekey_check_timeouts(100000) == 25000 && n_reports == 0);
    assert(mousekey_check_timeouts(125000) == 30000 && n_reports == 2);
    /* a jiggle while the LED is busy: not shown, not later either (only the key's and a stop's are at once) */
    assert(!mousekey_jiggle_led_b(125000, true, &on));
    assert(!mousekey_jiggle_led_b(125100, false, &on) && !mousekey_jiggle_led_b(125300, false, &on));
    mousekey_autoclick(K_MS_BTN1, 130000); /* auto click is input */
    n_reports = 0;
    mousekey_check_timeouts(160000);
    for (unsigned i = 0; i < n_reports; i++) assert(reports[i].x == 0);
    mousekey_autoclick(0, 160100);
    mousekey_jiggle_stop(170000);
    assert(!mousekey_jiggling() && !mousekey_has_active());
    assert(mousekey_jiggle_led_t(170000, &on) && !on && mousekey_jiggle_led_t(170100, &on) && on);
    assert(mousekey_jiggle_led_t(170300, &on) && on);
    assert(!mousekey_jiggle_led_t(170400, &on)); /* off: two */
    mousekey_jiggle_on(180000);
    mousekey_jiggle_off();
    assert(!mousekey_jiggling());
    /* a low battery stops it without flashes (the battery warning says why) */
    mousekey_jiggle_on(190000);
    assert(mousekey_jiggle_led_t(190000, &on) && !mousekey_jiggle_led_t(190400, &on));
    mousekey_repeats_stop(191000);
    assert(!mousekey_jiggling() && !mousekey_jiggle_led_t(191000, &on));
    /* a jiggle's pattern going busy midway: the rest dropped; a stop's flashes at once, busy or not */
    mousekey_jiggle_on(200000);
    assert(!mousekey_jiggle_led_t(200400, &on));
    n_reports = 0;
    assert(mousekey_check_timeouts(230000) == 30000 && n_reports == 2);
    assert(mousekey_jiggle_led_b(230000, false, &on) && on && !jiggle_orange);
    assert(!mousekey_jiggle_led_b(230100, true, &on) && !mousekey_jiggle_led_b(230200, false, &on));
    mousekey_jiggle_stop(231000);
    assert(mousekey_jiggle_led_b(231000, true, &on) && !on && mousekey_jiggle_led_b(231100, true, &on) && on);
    assert(!mousekey_jiggle_led_b(231400, true, &on));
    puts("  jiggle: 30 s idle, 1 right and back, input and sleep wait; the key and off: at once; a jiggle busy: not shown");
}

/* The lock's Fn (mousekey_fast): the cursor at twice its speed, ramp included; the wheel
 * unchanged; slow ignored meanwhile; outside the lock or after unlocking, off. And a key the lock
 * ignores shows its reminder flash at once. */
static void test_lock_fast_and_remind(void) {
    reset();
    mousekey_fast(true); /* not locked: nothing */
    assert(!mousekey_fast_on());
    mousekey_lock_set(true, 0);
    mousekey_fast(true);
    assert(mousekey_fast_on());
    press(K_MS_RIGHT, 1000);
    assert(last()->x == 1);                       /* the press is still a 1-count nudge */
    mousekey_check_timeouts(1010);
    assert(last()->x == 16);                      /* first repeat: 2 x move_delta */
    run(1010, 1010 + 20 * 40);
    assert(last()->x == 127);                     /* 2 x 80, capped at 127 */
    mousekey_fast(false);                         /* Fn up: back to normal at once */
    mousekey_check_timeouts(1010 + 20 * 41);
    assert(last()->x == 80);
    release(K_MS_RIGHT, 2000);
    mousekey_fast(true);
    press(K_MS_WH_UP, 3000);                      /* the wheel too: twice the rate */
    assert(last()->v == 1 && mousekey_check_timeouts(3010) == 40 && last()->v == 1);
    release(K_MS_WH_UP, 3100);
    mousekey_fast(false);
    press(K_MS_WH_UP, 4000);
    assert(last()->v == 1 && mousekey_check_timeouts(4010) == 80 && last()->v == 1);
    release(K_MS_WH_UP, 4100);
    mousekey_slow_toggle(5000);                   /* slow with Fn: 1/3, same timing */
    mousekey_fast(false);
    press(K_MS_RIGHT, 5000);
    assert(mousekey_check_timeouts(5010) == 20 && last()->x == 5); /* slow: 2/3, every 20 ms */
    release(K_MS_RIGHT, 5100);
    mousekey_fast(true);
    press(K_MS_RIGHT, 5200);
    assert(mousekey_check_timeouts(5210) == 20 && last()->x == 2); /* + Fn: 1/3 of each step (2.67: 2, 4/6 carried) */
    unsigned before = n_reports;
    mousekey_check_timeouts(5230);
    assert(n_reports == before + 1 && last()->x == 3); /* the same timing as standard (2.67 + 4/6: 3) */
    release(K_MS_RIGHT, 5300);
    press(K_MS_WH_UP, 5400);                      /* the wheel: slow + Fn, 1/3 the rate (80 x 3), the same delay */
    assert(mousekey_check_timeouts(5410) == 240 && last()->v == 1);
    release(K_MS_WH_UP, 5500);
    mousekey_fast(false);
    press(K_MS_WH_UP, 5510);                      /* slow alone: 2/3 the rate (80 x 3/2) */
    assert(mousekey_check_timeouts(5520) == 120);
    release(K_MS_WH_UP, 5560);
    mousekey_fast(true);
    mousekey_fast(false);
    mousekey_slow_toggle(5600);
    mousekey_fast(true);                          /* standard with Fn: twice */
    press(K_MS_RIGHT, 5700);
    assert(mousekey_check_timeouts(5710) == 20 && last()->x == 16);
    release(K_MS_RIGHT, 5800);
    mousekey_lock_set(false, 6000);               /* unlocking ends it */
    assert(!mousekey_fast_on());

    bool on;
    mousekey_lock_set(true, 10000);
    assert(mousekey_lock_led(11500, &on) && !on); /* the period's dark part */
    mousekey_lock_warn(true, 11500);              /* a quick tap: lit only while held (claude.108) */
    assert(mousekey_lock_led(11500, &on) && on && mousekey_lock_led_timeout(11530) == portMAX_DELAY);
    mousekey_lock_warn(false, 11560);
    assert(mousekey_lock_led(11560, &on) && !on); /* dark at the release, no minimum */
    /* then 1 s without the periodic flash (claude.111); one at once at its end, the 1.5 s period from there */
    assert(mousekey_lock_led_timeout(11560) == 1000);
    assert(mousekey_lock_led(12235, &on) && !on && mousekey_lock_led(12559, &on) && !on);
    assert(mousekey_lock_led(12560, &on) && on && mousekey_lock_led_timeout(12560) == 100);
    assert(mousekey_lock_led(12685, &on) && !on);
    assert(mousekey_lock_led(14059, &on) && !on && mousekey_lock_led(14060, &on) && on);
    mousekey_lock_set(false, 19500);
    /* auto click pauses while Cmd, Ctrl or Option is held: the button up, no clicks; then again */
    reset();
    mousekey_lock_set(true, 20000);
    mousekey_autoclick(K_MS_BTN1, 21000);
    assert(last()->buttons == 0x01);
    mousekey_autoclick_pause(true, 21010);
    assert(last()->buttons == 0x00);
    unsigned n = n_reports;
    assert(mousekey_check_timeouts(21500) == 900000 /* the lock: auto click, paused or not, is use */ && n_reports == n);
    mousekey_autoclick_pause(false, 22000);
    assert(last()->buttons == 0x01 && mousekey_check_timeouts(22000) == 18);
    mousekey_lock_set(false, 23000);
    puts("  lock: Fn doubles cursor and wheel; while slow, Fn halves them (1/8); an ignored key reminds at once; auto click pauses");
}

/* Ignored keys in the lock: orange lit only while any is held (no minimum, claude.108);
 * latched or not. After each, 1 s without the periodic flash. */
static void test_lock_warning(void) {
    reset();
    bool on;
    TickType_t t = 30000;
    mousekey_lock_set(true, t);
    t += 1000; /* past the 1 s orange */
    /* held 2 s: lit all along, no timeout while held; dark at the release */
    mousekey_lock_warn(true, t);
    for (TickType_t q = t; q < t + 2000; q += 50) assert(mousekey_lock_led(q, &on) && on);
    assert(mousekey_lock_led_timeout(t + 1000) == portMAX_DELAY);
    mousekey_lock_warn(false, t + 2000);
    assert(mousekey_lock_led(t + 2000, &on) && !on && mousekey_lock_led_timeout(t + 2000) == 1000);
    /* typing: overlapping keys keep it lit until the last is up, then dark at once */
    TickType_t k = t + 3000;
    mousekey_lock_warn(true, k);
    mousekey_lock_warn(true, k + 80);  /* a second key before the first is up */
    mousekey_lock_warn(false, k + 100);
    assert(mousekey_lock_led(k + 120, &on) && on); /* the second still held */
    mousekey_lock_warn(false, k + 150);
    assert(mousekey_lock_led(k + 150, &on) && !on); /* the last one up: dark */
    mousekey_lock_warn(true, k + 300); /* a third tap: lit again while held, during the pause too */
    assert(mousekey_lock_led(k + 300, &on) && on && mousekey_lock_led(k + 349, &on) && on);
    mousekey_lock_warn(false, k + 350);
    assert(mousekey_lock_led(k + 350, &on) && !on);
    /* not locked: nothing; a release without a press: nothing */
    mousekey_lock_warn(false, k + 800);
    assert(mousekey_lock_led(k + 800, &on) && !on);
    /* latched button: the same warning and pause; then the latched 300 ms flash at once, every 1 s */
    mousekey_latch(K_MS_BTN1);
    TickType_t l = k + 10000;
    mousekey_lock_warn(true, l);
    assert(mousekey_lock_led(l, &on) && on && mousekey_lock_led(l + 99, &on) && on);
    mousekey_lock_warn(false, l + 100);
    for (TickType_t q = l + 100; q < l + 1100; q += 50) assert(mousekey_lock_led(q, &on) && !on);
    assert(mousekey_lock_led(l + 1100, &on) && on && mousekey_lock_led(l + 1399, &on) && on);
    assert(mousekey_lock_led(l + 1400, &on) && !on && mousekey_lock_led(l + 2099, &on) && !on);
    assert(mousekey_lock_led(l + 2100, &on) && on);
    mousekey_latch(0);
    /* the slow toggle during the pause: its flashes at once, then 1 s from their end (the longer
     * pause wins) */
    mousekey_lock_warn(true, l + 6000);
    mousekey_lock_warn(false, l + 6050);
    mousekey_slow_toggle(l + 6500);
    assert(mousekey_lock_led(l + 6500, &on) && !on && mousekey_lock_led(l + 6650, &on) && on);
    assert(mousekey_lock_led(l + 6750, &on) && !on && mousekey_lock_led(l + 6850, &on) && on);
    assert(mousekey_lock_led(l + 7899, &on) && !on && mousekey_lock_led(l + 7900, &on) && on);
    mousekey_slow_toggle(l + 8950);
    /* unlocked while a key is held: no warning; its release changes nothing */
    mousekey_lock_warn(true, l + 9000);
    mousekey_lock_set(false, l + 9100);
    mousekey_lock_warn(false, l + 9200);
    mousekey_lock_warn(true, l + 9300); /* not locked: ignored */
    mousekey_lock_warn(false, l + 9350);
    mousekey_lock_set(true, l + 10000);
    assert(mousekey_lock_led(l + 10900, &on) && !on); /* the lock's own pattern: dark part */
    mousekey_lock_set(false, l + 14000);
    puts("  lock warning: lit while an ignored key is held (only while held, no minimum), latched or not, then 1 s without the periodic flash");
}

/* Jiggle flashes in the lock (on, off, each jiggle): no periodic flash in their way, and 1 s
 * without it after them (claude.111; was 2 s) */
static void test_lock_pause_jiggle(void) {
    reset();
    bool on;
    mousekey_lock_set(true, 50000);
    mousekey_jiggle_on(51000); /* dark, blue, orange, blue, 51000-51400 */
    assert(mousekey_jiggle_led_t(51100, &on) && on && !mousekey_jiggle_led_t(51400, &on));
    assert(mousekey_lock_led(51875, &on) && !on); /* paused */
    assert(mousekey_lock_led(52399, &on) && !on && mousekey_lock_led(52400, &on) && on);
    mousekey_jiggle_stop(54000); /* two blue flashes, 54000-54400 */
    assert(mousekey_jiggle_led_t(54100, &on) && on && !mousekey_jiggle_led_t(54400, &on));
    assert(mousekey_lock_led(55399, &on) && !on && mousekey_lock_led(55400, &on) && on);
    mousekey_jiggle_on(57000);
    assert(mousekey_jiggle_led_t(57000, &on) && !mousekey_jiggle_led_t(57600, &on));
    unsigned n = n_reports;
    mousekey_check_timeouts(87000); /* 30 s without input: a jiggle and its blue, orange, blue */
    assert(n_reports == n + 2);
    assert(mousekey_jiggle_led_t(87000, &on) && on);
    TickType_t end = 87000 + 3 * 100; /* MK_JIGGLE_TICK_MS (mousekey.c) */
    assert(!mousekey_jiggle_led_t(end, &on));
    assert(mousekey_lock_led(87400, &on) && !on); /* a period's flash time: paused */
    assert(mousekey_lock_led(end + 999, &on) && !on && mousekey_lock_led(end + 1000, &on) && on);
    mousekey_jiggle_off();
    mousekey_lock_set(false, 95000);
    puts("  lock pause: jiggle on, off and each jiggle: 1 s without the periodic flash after them");
}

/* claude.62: latched + jiggle flash during the pause; auto click over a warning; the
 * public pause (the power module's blinks); both colours from one call */
static void test_lock_fixes(void) {
    reset();
    bool on;
    mousekey_lock_set(true, 60000);
    /* latched: the pause is dark, so a jiggle flash shows at once */
    mousekey_latch(K_MS_BTN1);
    mousekey_jiggle_on(61000);
    assert(mousekey_lock_led(61000, &on) && !on);
    assert(mousekey_jiggle_led_b(61000, on, &on) && !on);  /* not busy: shown now, dark first */
    assert(mousekey_jiggle_led_b(61100, false, &on) && on); /* its first blue */
    assert(!mousekey_jiggle_led_b(61400, false, &on));  /* over: the pause from 61400 */
    assert(mousekey_lock_led(61500, &on) && !on && mousekey_lock_led(62399, &on) && !on); /* 1 s pause */
    assert(mousekey_lock_led(62400, &on) && on && mousekey_lock_led(62699, &on) && on); /* 300 ms */
    assert(mousekey_lock_led(62700, &on) && !on && mousekey_lock_led(63400, &on) && on); /* every 1 s */
    mousekey_latch(0);
    /* auto click: an ignored key held doesn't light orange steadily; the clicks show */
    mousekey_autoclick(K_MS_BTN1, 70000);
    mousekey_lock_leds_t l;
    assert(mousekey_lock_leds(70000, &l) && l.blue_shown && !l.blue && l.orange && l.left == 10);
    mousekey_lock_warn(true, 70160);
    assert(mousekey_lock_leds(70160, &l) && !l.orange && l.blue_shown && !l.blue && l.left == 20);
    assert(mousekey_lock_leds(70180, &l) && l.orange && l.left == 10);
    mousekey_lock_warn(false, 71000);
    mousekey_autoclick(0, 72500);
    /* the public pause: dark for 1 s from its argument, then a flash at once (a key within 6 s;
     * quiet, the 10 s rhythm instead: test_lock_pause_jiggle) */
    mousekey_activity(90000);
    mousekey_lock_pause(90000);
    assert(mousekey_lock_led(90000, &on) && !on && mousekey_lock_led(90999, &on) && !on);
    assert(mousekey_lock_led(91000, &on) && on);
    mousekey_lock_set(false, 95000);
    mousekey_lock_pause(95500); /* unlocked: nothing */
    assert(mousekey_lock_leds(95400, &l) && l.blue_shown && !l.orange); /* the unlock's blue 500 ms */
    assert(!mousekey_lock_leds(96500, &l) && l.left == portMAX_DELAY);
    /* slow and latched: one 300 ms flash every 1 s all the same (the latch is what it shows), ending
     * with the period */
    reset();
    mousekey_slow_toggle(99000); /* outside the lock: the global slow speed */
    mousekey_lock_set(true, 100000);
    mousekey_latch(K_MS_BTN1);
    assert(mousekey_lock_led(101999, &on) && !on && mousekey_lock_led(102000, &on) && on);
    assert(mousekey_lock_led(102299, &on) && on && mousekey_lock_led(102300, &on) && !on);
    assert(mousekey_lock_led(102550, &on) && !on); /* no second one */
    /* starting a latch (mousekey_latch_start): its flash at once after 100 ms dark, every 1 s from it */
    mousekey_latch(0);
    mousekey_latch_start(K_MS_BTN1, 103300);
    assert(mousekey_lock_led(103300, &on) && !on && mousekey_lock_led_timeout(103300) == 100);
    assert(mousekey_lock_led(103400, &on) && on && mousekey_lock_led(103699, &on) && on);
    assert(mousekey_lock_led(103700, &on) && !on && mousekey_lock_led(104399, &on) && !on);
    assert(mousekey_lock_led(104400, &on) && on && mousekey_lock_led(104700, &on) && !on);
    mousekey_latch(0);
    mousekey_lock_set(false, 106000);
    puts("  lock fixes: latched pause dark (a jiggle flash at once), auto click over the warning, public pause, one call");
}

/* The lock's periodic flash: every 1.5 s (1 s latched) for as long as the lock lasts, keys or none */
static void test_lock_always(void) {
    reset();
    TickType_t sp[48];
    mousekey_lock_set(true, 200000); /* the orange 500 ms, the speed at 201000, then every 1.5 s */
    unsigned n = led_spans(200000, 230000, sp, 24);
    assert(n == 21 && sp[0] == 0 && sp[1] == 500 && sp[2] == 1000 && sp[40] == 29500);
    mousekey_latch(K_MS_BTN1);
    n = led_spans(240000, 260000, sp, 20); /* latched: 300 ms every 1 s (claude.109) */
    assert(n == 20 && sp[1] == 300 && sp[2] - sp[0] == 1000);
    mousekey_latch(0);
    mousekey_lock_set(false, 300000);
    puts("  lock: the periodic flash every 1.5 s for as long as it lasts, keys or none");
}

/* A latch left 60 s without a key lets go by itself (blue twice, still locked); a key press or a
 * mouse key held keeps it */
static void test_latch_idle(void) {
    reset();
    bool blue;
    mousekey_lock_set(true, 400000);
    mousekey_latch_start(K_MS_BTN1, 401000);
    assert(mousekey_has_active() && mousekey_check_timeouts(401000) == 60000);
    assert(mousekey_check_timeouts(460999) == 1 && mousekey_latched());
    mousekey_activity(460999); /* a key: 60 s from it */
    assert(mousekey_check_timeouts(461000) == 59999 && mousekey_latched());
    press(K_MS_RIGHT, 470000); /* dragging: held for 70 s, still latched */
    for (TickType_t t = 470000; t < 540000; t += 10000) mousekey_check_timeouts(t);
    assert(mousekey_latched());
    release(K_MS_RIGHT, 540000);
    mousekey_check_timeouts(599999);
    assert(mousekey_latched());
    mousekey_check_timeouts(600000); /* 60 s after the release: let go */
    assert(!mousekey_latched() && mousekey_locked() && last()->buttons == 0);
    assert(mousekey_lock_led_blue(600000, &blue) && !blue && mousekey_lock_led_blue(600100, &blue) && blue);
    assert(mousekey_check_timeouts(600500) == 839500); /* the lock's own 15 min, from the same input */
    mousekey_lock_set(false, 610000);
    puts("  latch idle: lets go after 60 s without a key (a held mouse key counts), blue x2");
}

/* The lock left 15 min without a key ends by itself (blue 500 ms); a key press, a mouse key held or
 * auto click starts the 15 min again, jiggle doesn't and goes on; a latch lets go at 60 s first */
static void test_lock_idle(void) {
    const TickType_t idle = 900000;
    bool blue;
    reset();
    mousekey_lock_set(true, 1000);
    assert(mousekey_has_active() && mousekey_check_timeouts(1000) == idle);
    assert(mousekey_check_timeouts(1000 + idle - 1) == 1 && mousekey_locked());
    mousekey_activity(1000 + idle - 1); /* a key */
    assert(mousekey_check_timeouts(1000 + idle) == idle - 1 && mousekey_locked());
    TickType_t t = 1000 + idle - 1 + idle;
    assert(mousekey_check_timeouts(t) == portMAX_DELAY && !mousekey_locked() && !mousekey_has_active());
    assert(mousekey_lock_led_blue(t, &blue) && blue && mousekey_lock_led_blue(t + 499, &blue) && blue);
    assert(!mousekey_lock_led_blue(t + 500, &blue) && n_reports == 0);

    reset(); /* a mouse key held for 20 min: 15 min from its release */
    mousekey_lock_set(true, 0);
    press(K_MS_BTN1, 1000);
    for (t = 1000; t <= 1200000; t += 1000) mousekey_check_timeouts(t);
    release(K_MS_BTN1, 1200000);
    assert(mousekey_check_timeouts(1200000 + idle - 1) == 1 && mousekey_locked());
    mousekey_check_timeouts(1200000 + idle);
    assert(!mousekey_locked());

    reset(); /* auto click: never while it runs, 15 min from its end */
    mousekey_lock_set(true, 0);
    mousekey_autoclick(K_MS_BTN1, 0);
    for (t = 0; t <= 1200000; t += 20) { mousekey_check_timeouts(t); n_reports = 0; }
    assert(mousekey_locked() && mousekey_autoclicking());
    mousekey_autoclick(0, 1200000);
    mousekey_check_timeouts(1200000 + idle - 1);
    assert(mousekey_locked());
    mousekey_check_timeouts(1200000 + idle);
    assert(!mousekey_locked());

    reset(); /* jiggle: doesn't hold the lock, goes on after it */
    mousekey_lock_set(true, 0);
    mousekey_jiggle_on(0);
    for (t = 0; t < idle; t += 1000) mousekey_check_timeouts(t);
    assert(mousekey_locked() && n_reports == 2 * 29);
    mousekey_check_timeouts(idle);
    assert(!mousekey_locked() && mousekey_jiggling() && n_reports == 2 * 30);
    mousekey_check_timeouts(idle + 30000);
    assert(n_reports == 2 * 31);

    reset(); /* latched: lets go at 60 s, the lock ends 15 min after the same input */
    mousekey_lock_set(true, 0);
    mousekey_latch_start(K_MS_BTN1, 1000);
    assert(mousekey_check_timeouts(61000) == idle - 60000 && !mousekey_latched() && mousekey_locked());
    mousekey_check_timeouts(1000 + idle);
    assert(!mousekey_locked());
    reset();
    puts("  lock idle: ends after 15 min without a key (mouse keys, auto click count; jiggle doesn't)");
}

int main(void) {
    test_not_mouse();
    test_move_and_accelerate();
    test_directions();
    test_buttons();
    test_wheel();
    test_cursor_and_wheel_together();
    test_accel_keys();
    test_clear();
    test_config();
    test_lock_led();
    test_autoclick();
    test_autoclick_led();
    test_jiggle();
    test_lock_slow();
    test_slow_fraction();
    test_slow_held_led();
    test_lock_fast_and_remind();
    test_lock_warning();
    test_lock_pause_jiggle();
    test_lock_fixes();
    test_lock_always();
    test_latch_idle();
    test_lock_idle();
    puts("mouse key tests passed");
    return 0;
}
