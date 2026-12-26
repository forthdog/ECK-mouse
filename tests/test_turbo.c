/* Key turbo (keys/turbo.c): presses and releases at both rates (the global mouse speed: standard
 * 28 per second, slow 12), the key held on the keyboard, arming and its timeout, and the LED. */
#include <assert.h>
#include <stdio.h>

#include "turbo.h"
#include "keys.h"
#include "mono_time.h"

/* Inputs only move forward in time within a test (mono_time.h; LED reads may look back); turbo_reset starts the clock over */
#define turbo_reset() (mono_reset(), slow = false, turbo_reset())
#define turbo_arm(t) turbo_arm(MONO(t))
#define turbo_start(k, t) turbo_start((k), MONO(t))
#define turbo_stop(t, s) turbo_stop(MONO(t), (s))
#define turbo_hold(h, t) turbo_hold((h), MONO(t))
#define turbo_pause(p, t) turbo_pause((p), MONO(t))
#define turbo_check_timeouts(t) turbo_check_timeouts(MONO(t))

/* The global mouse speed (keys/mousekey.c, Fn+A) */
static bool slow;
bool mousekey_slow(void) { return slow; }

/* Host side: the turbo's key presses */
static int downs, ups;
static bool key_down;
static uint16_t last_key;
void usb_process_key(uint16_t keycode, bool pressed) {
    last_key = keycode;
    key_down = pressed;
    if (pressed) downs++;
    else ups++;
}

/* Runs the turbo from `from` to `to` following its own timeouts, as keyboard_check does */
static void run(TickType_t from, TickType_t to) {
    for (TickType_t t = from; t < to;) {
        TickType_t next = turbo_check_timeouts(t);
        if (next == portMAX_DELAY) break;
        t += next;
    }
}

static void test_presses(void) {
    turbo_reset();
    assert(!turbo_has_active());
    assert(turbo_key_ok(HID_KEY_A) && turbo_key_ok(HID_KEY_5) && turbo_key_ok(0x73));
    assert(!turbo_key_ok(HID_KEY_ESCAPE) && !turbo_key_ok(0xE1) && !turbo_key_ok(0x03) && !turbo_key_ok(K_KEY_TURBO));
    turbo_arm(1000);
    assert(turbo_armed() && turbo_has_active() && !turbo_target());
    turbo_start(HID_KEY_Z, 1000);
    assert(!turbo_armed() && turbo_target() == HID_KEY_Z);
    /* standard (start-up): 28 per second (27.8), a 36 ms period, 18 ms down, 18 ms up */
    assert(turbo_check_timeouts(1000) == 18 && key_down && last_key == HID_KEY_Z && downs == 1);
    assert(turbo_check_timeouts(1018) == 18 && !key_down && ups == 1);
    downs = ups = 0;
    run(1036, 2044);
    assert(downs == 28 && ups == 28);
    /* Fn+A (slow) in the up phase: the new rate at once, starting with a press; 12 per second, 42 / 42 */
    slow = true;
    assert(turbo_check_timeouts(2050) == 42 && key_down);
    assert(turbo_check_timeouts(2092) == 42 && !key_down);
    downs = ups = 0;
    run(2134, 3142); /* 12 periods */
    assert(downs == 12 && ups == 12);
    assert(turbo_check_timeouts(3142) == 42 && key_down);
    /* back to standard while down: restarts with a press (stays down), 18 ms */
    slow = false;
    assert(turbo_check_timeouts(3160) == 18 && key_down);
    assert(turbo_check_timeouts(3178) == 18 && !key_down);
    /* stop: the key up, nothing left */
    assert(turbo_check_timeouts(3196) == 18 && key_down);
    turbo_stop(3206, false);
    assert(!key_down && !turbo_has_active() && turbo_check_timeouts(3216) == portMAX_DELAY);
    puts("  presses: standard 28 per second (18/18 ms), slow 12 (42/42), Fn+A changes it at once, stop");
}

static void test_arm_and_change(void) {
    turbo_reset();
    bool blue, orange;
    turbo_arm(0);
    turbo_start(HID_KEY_A, 0);
    turbo_check_timeouts(0);
    assert(key_down && last_key == HID_KEY_A);
    /* the turbo key while repeating: the key up and forgotten, armed as from nothing */
    turbo_arm(10);
    assert(turbo_armed() && !turbo_target() && !key_down && last_key == HID_KEY_A);
    assert(turbo_led(10, &blue, &orange) && orange && !blue); /* the armed flashes at once */
    turbo_check_timeouts(25);
    assert(!key_down);
    turbo_start(HID_KEY_A, 30); /* the same key again: from now */
    assert(!turbo_armed() && turbo_check_timeouts(30) == 18 && key_down);
    turbo_check_timeouts(50);
    /* another key */
    turbo_arm(110);
    turbo_start(HID_KEY_B, 110);
    assert(!key_down && last_key == HID_KEY_A);
    assert(turbo_check_timeouts(110) == 18 && key_down && last_key == HID_KEY_B);
    turbo_check_timeouts(130);
    /* the turbo key while repeating, then left alone: nothing repeats after 10 s */
    turbo_arm(200);
    turbo_check_timeouts(10199);
    assert(turbo_armed());
    turbo_check_timeouts(10200);
    assert(!turbo_armed() && !turbo_target() && !turbo_has_active());
    /* timed out: blue twice (100 ms on / off, as Esc), then nothing */
    assert(turbo_led(10200, &blue, &orange) && !blue && !orange && turbo_led_timeout(10200) == 100); /* dark first */
    assert(turbo_led(10300, &blue, &orange) && blue && !orange);
    assert(turbo_led(10400, &blue, &orange) && !blue && !orange);
    assert(turbo_led(10500, &blue, &orange) && blue && !orange);
    assert(!turbo_led(10600, &blue, &orange));
    /* repeating, the turbo key twice: stopped, blue twice, nothing repeats */
    turbo_arm(11000);
    turbo_start(HID_KEY_C, 11000);
    turbo_arm(11500);
    turbo_arm(11600);
    assert(!turbo_armed() && !turbo_target() && !turbo_has_active());
    assert(turbo_led(11600, &blue, &orange) && !blue && !orange && turbo_led(11700, &blue, &orange) && blue);
    assert(turbo_led(11800, &blue, &orange) && !blue && turbo_led(11900, &blue, &orange) && blue);
    assert(!turbo_led(12000, &blue, &orange));
    /* the repeating key held when the turbo key is pressed: left to the keyboard (no release sent) */
    turbo_arm(13000);
    turbo_start(HID_KEY_D, 13000);
    turbo_hold(true, 13100);
    int ups0 = ups;
    turbo_arm(13200);
    assert(ups == ups0 && !turbo_target());
    turbo_hold(false, 13300); /* its release: nothing for the turbo */
    assert(turbo_check_timeouts(13300) > 0 && !turbo_target());
    turbo_stop(14000, false);
    puts("  arming: the turbo key while repeating stops it and chooses again; 10 s timeout or the turbo key again: nothing repeats");
}

static void test_hold(void) {
    turbo_reset();
    turbo_arm(0);
    turbo_start(HID_KEY_X, 0);
    turbo_check_timeouts(0);
    assert(key_down);
    /* the key pressed on the keyboard: its own. The turbo's press is let go first, once: a hold-tap
     * held as its hold (SpaceFn as Fn) sends no tap, so it would stay down on the host */
    int u = ups;
    turbo_hold(true, 10);
    assert(ups == u + 1 && !key_down);
    turbo_hold(true, 12); /* again: nothing more */
    assert(ups == u + 1);
    u = ups;
    assert(turbo_check_timeouts(20) == portMAX_DELAY && ups == u && !key_down);
    turbo_check_timeouts(500);
    assert(ups == u && !key_down);
    /* held in the up phase: nothing to let go */
    turbo_hold(false, 520);
    assert(turbo_check_timeouts(520) == 18 && key_down);  /* 18 ms down from 520 */
    assert(turbo_check_timeouts(545) == 11 && !key_down); /* then up, until 556 */
    u = ups;
    turbo_hold(true, 550);
    assert(ups == u);
    /* its release goes to the host as a key release (keyboard.c); then the turbo starts over */
    key_down = false;
    turbo_hold(false, 600);
    assert(turbo_check_timeouts(600) == 18 && key_down);
    /* Esc while held: the key's own release is still to come, so nothing sent now */
    turbo_hold(true, 700);
    u = ups;
    turbo_stop(710, false);
    assert(ups == u && !turbo_has_active());
    puts("  held: the repeating key pressed on the keyboard is its own until released");
}

static void test_pause(void) {
    turbo_reset();
    turbo_arm(0);
    turbo_start(HID_KEY_Q, 0);
    turbo_check_timeouts(0);
    assert(key_down);
    turbo_pause(true, 10); /* Cmd held: the key up at once, no presses */
    assert(!key_down && turbo_check_timeouts(10) == portMAX_DELAY);
    int d = downs;
    turbo_check_timeouts(500);
    assert(downs == d);
    turbo_pause(false, 600); /* released: a press at once, then the rate */
    assert(turbo_check_timeouts(600) == 18 && key_down && downs == d + 1);
    turbo_stop(700, false);
    puts("  pause: Cmd / Ctrl / Option held, no presses; released, from then");
}

static void test_led(void) {
    turbo_reset();
    bool blue, orange;
    assert(!turbo_led(0, &blue, &orange) && turbo_led_timeout(0) == portMAX_DELAY);
    /* armed: orange 100 ms on / off at once, on and on, nothing else */
    turbo_arm(1000);
    assert(turbo_led(1000, &blue, &orange) && orange && !blue && turbo_led_timeout(1000) == 100);
    assert(turbo_led(1100, &blue, &orange) && !blue && !orange && turbo_led_timeout(1150) == 50);
    assert(turbo_led(1199, &blue, &orange) && !orange && turbo_led(1200, &blue, &orange) && orange && !blue);
    for (TickType_t t = 1000; t < 3000; t += 200) {
        assert(turbo_led(t, &blue, &orange) && orange && !blue);
        assert(turbo_led(t + 99, &blue, &orange) && orange && !blue);
        assert(turbo_led(t + 100, &blue, &orange) && !orange && !blue);
        assert(turbo_led(t + 199, &blue, &orange) && !orange && !blue);
    }
    /* repeating: orange for the first 10 ms of each press, nothing else (blue dark, never the board's) */
    turbo_start(HID_KEY_Q, 4000);
    turbo_check_timeouts(4000);
    assert(turbo_led(4000, &blue, &orange) && orange && !blue && turbo_led_timeout(4000) == 10);
    assert(turbo_led(4010, &blue, &orange) && !orange && !blue && turbo_led_timeout(4010) == 26);
    assert(turbo_led(4036, &blue, &orange) && orange && !blue);
    for (TickType_t t = 4000; t < 9000; t += 36) {
        assert(turbo_led(t, &blue, &orange) && orange && !blue);
        assert(turbo_led(t + 9, &blue, &orange) && orange && !blue);
        assert(turbo_led(t + 10, &blue, &orange) && !orange && !blue);
        assert(turbo_led(t + 35, &blue, &orange) && !orange && !blue);
    }
    /* slow (Fn+A): 10 ms lit, 74 dark, from the change */
    slow = true;
    turbo_check_timeouts(9010);
    assert(turbo_led(9010, &blue, &orange) && orange && !blue && turbo_led_timeout(9010) == 10);
    assert(turbo_led(9020, &blue, &orange) && !orange && !blue && turbo_led_timeout(9020) == 74);
    assert(turbo_led(9094, &blue, &orange) && orange);
    /* the key held on the keyboard, or Cmd held: dark, still the turbo's */
    turbo_hold(true, 9200);
    assert(turbo_led(9210, &blue, &orange) && !orange && !blue && turbo_led_timeout(9210) == portMAX_DELAY);
    turbo_hold(false, 9300);
    turbo_check_timeouts(9300);
    assert(turbo_led(9300, &blue, &orange) && orange);
    turbo_pause(true, 9320);
    assert(turbo_led(9330, &blue, &orange) && !orange && !blue);
    turbo_pause(false, 9400);
    turbo_check_timeouts(9400);
    assert(turbo_led(9400, &blue, &orange) && orange);
    turbo_stop(9420, true); /* Esc: blue off, on, off, on (100 ms each, dark first), then nothing */
    assert(turbo_led(9420, &blue, &orange) && !blue && !orange && turbo_led_timeout(9420) == 100);
    assert(turbo_led(9520, &blue, &orange) && blue && !orange);
    assert(turbo_led(9620, &blue, &orange) && !blue);
    assert(turbo_led(9720, &blue, &orange) && blue);
    assert(!turbo_led(9820, &blue, &orange) && turbo_led_timeout(9820) == portMAX_DELAY);
    turbo_stop(10000, true); /* nothing to stop: no flashes */
    assert(!turbo_led(10000, &blue, &orange));
    turbo_arm(10100);
    turbo_start(HID_KEY_Q, 10100);
    turbo_stop(10200, false); /* the lock or no host: no flashes */
    assert(!turbo_led(10200, &blue, &orange));
    puts("  LED: arming, orange 100/100 flashes; repeating, orange for the first 10 ms of each press (every 36 / 84 ms), else dark; Esc: blue x2");
}

/* Repeating for long: the LED lights 10 ms at each press, both rates */
static void test_led_long(void) {
    turbo_reset();
    bool blue, orange;
    turbo_arm(100000);
    turbo_start(HID_KEY_Q, 100000);
    for (int pass = 0; pass < 2; pass++) {
        slow = pass == 1;
        TickType_t from = 100000 + (TickType_t)pass * 30000, t = from;
        int d0 = downs;
        unsigned lit = 0;
        while (t < from + 30000) {
            bool was = key_down;
            TickType_t next = turbo_check_timeouts(t), led = turbo_led_timeout(t);
            assert(turbo_led(t, &blue, &orange) && !blue);
            if (key_down && !was) assert(orange && led == 10); /* each press: lit 10 ms */
            if (!key_down) assert(!orange);
            if (orange) lit++;
            t += next < led ? next : led;
        }
        /* 30 s / 36 ms: 834; slow from 130000, 12 ms into a press: it stays down, so 357 new downs of 358 */
        assert(downs - d0 == (slow ? 357 : 834) && lit == (slow ? 358U : 834U));
    }
    turbo_stop(170000, false);
    puts("  LED while repeating long: orange 10 ms at each press, 834 / 358 presses in 30 s");
}

int main(void) {
    test_presses();
    test_arm_and_change();
    test_hold();
    test_pause();
    test_led();
    test_led_long();
    puts("key turbo tests passed");
    return 0;
}
