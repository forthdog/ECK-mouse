#define HHKB_HYBRID 1
#include <assert.h>
#include <string.h>
#include "hybrid_power_logic.c"

static void test_battery(void) {
    assert(pwr_batt_raw_level(false, false, false) == 0);
    assert(pwr_batt_raw_level(true, false, false) == 1);
    assert(pwr_batt_raw_level(true, true, false) == 2);
    assert(pwr_batt_raw_level(false, false, true) == 3); // PB9 wins
    assert(pwr_batt_percent(0, false) == 100 && pwr_batt_percent(1, false) == 15);
    assert(pwr_batt_percent(2, false) == 5 && pwr_batt_percent(3, false) == 0);
    assert(pwr_batt_percent(3, true) == 100); // USB power

    pwr_batt_filter_t f;
    pwr_batt_filter_init(&f, 0);
    assert(pwr_batt_filter_update(&f, 2) == 2); // worse latches at once
    for (int i = 0; i < 10; i++) assert(pwr_batt_filter_update(&f, 0) == 2);
    assert(pwr_batt_filter_update(&f, 0) == 0); // better after more than 10 samples
    for (int i = 0; i < 8; i++) pwr_batt_filter_update(&f, 1);
    assert(f.latched == 1);
    pwr_batt_filter_init(&f, 3);
    for (int i = 0; i < 6; i++) pwr_batt_filter_update(&f, 1);
    pwr_batt_filter_update(&f, 3); // a relapse restarts the count
    for (int i = 0; i < 10; i++) assert(pwr_batt_filter_update(&f, 1) == 3);
    assert(pwr_batt_filter_update(&f, 1) == 1);
}

static void test_debounce(void) {
    pwr_debounce_t d = {0};
    assert(!pwr_debounce_update(&d, true, 2));
    assert(pwr_debounce_update(&d, true, 2));
    assert(pwr_debounce_update(&d, false, 2)); // one glitch is ignored
    assert(pwr_debounce_update(&d, true, 2));
    assert(pwr_debounce_update(&d, false, 2));
    assert(!pwr_debounce_update(&d, false, 2));
}

static void test_switch(void) {
    pwr_switch_t s = {0};
    // Tap under 100 ms: nothing.
    assert(pwr_switch_update(&s, true, 1000) == PWR_SW_NONE);
    assert(pwr_switch_update(&s, false, 1050) == PWR_SW_NONE);
    // Short press.
    assert(pwr_switch_update(&s, true, 2000) == PWR_SW_NONE);
    assert(pwr_switch_update(&s, true, 2500) == PWR_SW_NONE);
    assert(pwr_switch_update(&s, false, 2600) == PWR_SW_SHORT);
    assert(pwr_switch_update(&s, false, 2700) == PWR_SW_NONE);
    // 2 s hold: OFF fires once while held, release adds nothing.
    assert(pwr_switch_update(&s, true, 5000) == PWR_SW_NONE);
    assert(pwr_switch_update(&s, true, 6999) == PWR_SW_NONE);
    assert(pwr_switch_update(&s, true, 7000) == PWR_SW_OFF);
    assert(pwr_switch_update(&s, true, 9000) == PWR_SW_NONE);
    assert(pwr_switch_update(&s, false, 9100) == PWR_SW_NONE);
    // Tick counter wrap.
    assert(pwr_switch_update(&s, true, 0xFFFFFF00U) == PWR_SW_NONE);
    assert(pwr_switch_update(&s, true, 0x00000800U) == PWR_SW_OFF);

    assert(pwr_wake_action(true, 999) == PWR_WAKE_WAIT);
    assert(pwr_wake_action(true, 1000) == PWR_WAKE_BLUE);
    assert(pwr_wake_action(false, 999) == PWR_WAKE_SLEEP);
    assert(pwr_wake_action(false, 1000) == PWR_WAKE_ON);
}

static int count_blinks(pwr_blink_t *b, int steps) {
    int rises = 0;
    bool last = false;
    for (int i = 0; i < steps; i++) {
        bool on = pwr_blink_step(b);
        if (on && !last) rises++;
        last = on;
    }
    return rises;
}

static void test_blink(void) {
    pwr_blink_t b = {0};
    assert(!pwr_blink_step(&b) && !pwr_blink_busy(&b));
    pwr_blink_start(&b, 3, 3);
    assert(pwr_blink_busy(&b));
    // 3 steps on, 3 off, three times.
    bool seq[18];
    for (int i = 0; i < 18; i++) seq[i] = pwr_blink_step(&b);
    for (int i = 0; i < 18; i++) assert(seq[i] == ((i % 6) < 3));
    assert(!pwr_blink_busy(&b) && !pwr_blink_step(&b));
    pwr_blink_start(&b, 4, 3);
    assert(count_blinks(&b, 100) == 4);
}

/* Orange blinks starting in `steps` 100 ms steps at a fixed level. */
static bool warn_last;
static int warn_blinks(pwr_warn_t *w, uint8_t level, bool active, int steps) {
    int rises = 0;
    for (int i = 0; i < steps; i++) {
        bool on = pwr_warn_step(w, level, active);
        if (on && !warn_last) rises++;
        warn_last = on;
    }
    return rises;
}

static void test_warn(void) {
    pwr_warn_t w = {0};
    assert(warn_blinks(&w, 0, true, 1000) == 0);
    assert(warn_blinks(&w, 2, false, 1000) == 0); // USB power or USB transport
    // Level 1: once at once, then every 30 slow counts (33 s).
    assert(warn_blinks(&w, 1, true, 1) == 1);
    assert(warn_blinks(&w, 1, true, 328) == 0);
    assert(warn_blinks(&w, 1, true, 330) == 1);
    // Level 2: changing level blinks twice at once, then twice every 15 counts (16.5 s).
    assert(warn_blinks(&w, 2, true, 24) == 2);
    assert(warn_blinks(&w, 2, true, 165 - 24) == 1); // the repeat starts on step 165
    assert(warn_blinks(&w, 0, true, 1) == 0); // batteries replaced
    assert(warn_blinks(&w, 3, true, 1649) == 2 + 2 * 9);
    assert(!pwr_warn_step(&w, 3, false) && w.level == 0);
}

static void test_auto_off(void) {
    pwr_auto_t a = {.power_saving = true};
    assert(!pwr_auto_off_due(&a));
    a.idle_ms = PWR_IDLE_OFF_MS;
    assert(pwr_auto_off_due(&a));
    a.usb_power = true;
    assert(!pwr_auto_off_due(&a)); // never on USB power
    a.usb_power = false;
    a.power_saving = false;
    assert(!pwr_auto_off_due(&a)); // SW6 ON: never
    a.power_saving = true;

    a.idle_ms = 9UL * 60UL * 1000UL;
    a.pairing = true;
    a.pairing_ms = PWR_PAIRING_OFF_MS;
    assert(!pwr_auto_off_due(&a)); // a key press within 10 min keeps pairing alive
    a.idle_ms = PWR_PAIRING_OFF_MS;
    assert(pwr_auto_off_due(&a));
    a.pairing_ms = 1000;
    assert(!pwr_auto_off_due(&a));

    a.pairing = false;
    a.standby = true;
    a.idle_ms = PWR_STANDBY_OFF_MS;
    a.standby_ms = PWR_STANDBY_OFF_MS - 1;
    assert(!pwr_auto_off_due(&a));
    a.standby_ms = PWR_STANDBY_OFF_MS;
    assert(pwr_auto_off_due(&a)); // host not there for a minute
    a.idle_ms = 100;
    assert(!pwr_auto_off_due(&a));
}

/* Pairing counts as unlinked, from the last key press: deep sleep at 10 min, off at 15, whichever
 * chip's 10 min end first */
static void test_unlinked_pairing(void) {
    const uint32_t now = 5000000, lost = 1000000, key = 4000000;
    assert(pwr_unlinked_since(false, false, now, lost, key) == now);  // linked
    assert(pwr_unlinked_since(false, true, now, lost, key) == now);
    assert(pwr_unlinked_since(true, false, now, lost, key) == lost);  // keys don't move it
    assert(pwr_unlinked_since(true, true, now, lost, key) == key);    // the pairing chord does
    assert(pwr_unlinked_since(true, true, now, key, lost) == key);    // never back
    assert(pwr_unlinked_since(true, true, 100, UINT32_MAX - 500, UINT32_MAX - 99) == UINT32_MAX - 99); // tick wrap

    for (int nrf_first = 0; nrf_first < 2; nrf_first++) {
        uint32_t since = lost, t = key, off_at = 0; // unlinked long before; the chord at key
        for (; !off_at && t < key + PWR_FULL_OFF_MS; t += 1000) {
            uint32_t end = key + PWR_PAIRING_OFF_MS + (nrf_first ? 0 : 5000U); // the nRF52's window
            pwr_auto_t a = {.power_saving = true, .unlinked = true, .pairing = t < end};
            since = pwr_unlinked_since(true, a.pairing, t, since, key);
            a.idle_ms = a.pairing_ms = t - key;
            a.unlinked_ms = t - since;
            if (pwr_auto_off_due(&a)) {
                assert(!nrf_first && t == key + PWR_PAIRING_OFF_MS);
                off_at = t + pwr_full_off_left(&a);
            } else if (pwr_unlinked_off_due(&a)) {
                assert(nrf_first);
                off_at = t;
            }
        }
        assert(off_at == key + PWR_UNLINKED_OFF_MS);
    }
}

/* Mouse fork: off 15 min after the Bluetooth link was lost (batteries, SW6 OFF) */
static void test_unlinked_off(void) {
    assert(PWR_UNLINKED_OFF_MS == 900000UL);
    assert(PWR_UNLINKED_OFF_MS > PWR_STANDBY_OFF_MS); // the 1 min deep sleep comes first
    pwr_auto_t a = {.power_saving = true, .unlinked = true};
    // deep sleep after 1 min unlinked: 14 min asleep, not 4 h
    a.idle_ms = a.unlinked_ms = PWR_STANDBY_OFF_MS;
    assert(pwr_full_off_left(&a) == PWR_UNLINKED_OFF_MS - PWR_STANDBY_OFF_MS);
    // link lost long after the last key: the 4 h rule can still come first
    a.idle_ms = PWR_FULL_OFF_MS - 1000;
    a.unlinked_ms = 0;
    assert(pwr_full_off_left(&a) == 1000);
    // linked: only the 4 h rule
    a.unlinked = false;
    a.idle_ms = PWR_STANDBY_OFF_MS;
    a.unlinked_ms = PWR_UNLINKED_OFF_MS;
    assert(pwr_full_off_left(&a) == PWR_FULL_OFF_MS - PWR_STANDBY_OFF_MS);
    assert(!pwr_unlinked_off_due(&a));
    a.unlinked = true;
    assert(pwr_full_off_left(&a) == 0); // off at once

    // awake (keys pressed: idle short) but unlinked for 15 min: off
    a.idle_ms = 100;
    a.unlinked_ms = PWR_UNLINKED_OFF_MS - 1;
    assert(!pwr_unlinked_off_due(&a));
    a.unlinked_ms = PWR_UNLINKED_OFF_MS;
    assert(pwr_unlinked_off_due(&a));
    assert(!pwr_auto_off_due(&a)); // not a deep sleep rule
    a.unlinked = false; // USB power: never unlinked (hybrid_power.c)
    assert(!pwr_unlinked_off_due(&a));
    a.unlinked = true;
    a.power_saving = false;
    assert(!pwr_unlinked_off_due(&a)); // SW6 ON: never
}

static void test_empty_off(void) {
    uint16_t steps = 0;
    for (uint16_t i = 1; i < PWR_EMPTY_OFF_STEPS; i++) assert(!pwr_empty_off_step(&steps, PWR_BATT_EMPTY, false));
    assert(!pwr_empty_off_step(&steps, 2, false)); // level recovered: count restarts
    for (uint16_t i = 1; i < PWR_EMPTY_OFF_STEPS; i++) assert(!pwr_empty_off_step(&steps, PWR_BATT_EMPTY, false));
    assert(pwr_empty_off_step(&steps, PWR_BATT_EMPTY, false));
    assert(!pwr_empty_off_step(&steps, PWR_BATT_EMPTY, true)); // never on USB power
    assert(steps == 0);
}

/* Mouse fork: off 4 h after the last key press, whichever rule started the deep sleep */
static void test_full_off(void) {
    assert(PWR_FULL_OFF_MS == 14400000UL);
    assert(PWR_FULL_OFF_MS > PWR_IDLE_OFF_MS); // the deep sleep always comes first
    pwr_auto_t a = {.power_saving = true};
    a.idle_ms = PWR_IDLE_OFF_MS;
    assert(pwr_full_off_left(&a) == 3UL * 60UL * 60UL * 1000UL); // 60 min rule: 3 h asleep
    a.idle_ms = PWR_PAIRING_OFF_MS;
    assert(pwr_full_off_left(&a) == PWR_FULL_OFF_MS - PWR_PAIRING_OFF_MS);
    a.idle_ms = PWR_STANDBY_OFF_MS;
    assert(pwr_full_off_left(&a) == PWR_FULL_OFF_MS - PWR_STANDBY_OFF_MS);
    a.idle_ms = PWR_FULL_OFF_MS - 1;
    assert(pwr_full_off_left(&a) == 1);
    a.idle_ms = PWR_FULL_OFF_MS;
    assert(pwr_full_off_left(&a) == 0); // off at once
    a.idle_ms = UINT32_MAX;
    assert(pwr_full_off_left(&a) == 0);

    // 5 %: jiggle, auto click and key turbo stop, on batteries only
    assert(!pwr_repeats_stop(0, false));
    assert(!pwr_repeats_stop(1, false)); // 15 %: still run
    assert(pwr_repeats_stop(2, false));
    assert(pwr_repeats_stop(PWR_BATT_EMPTY, false));
    assert(!pwr_repeats_stop(2, true));
    assert(!pwr_repeats_stop(PWR_BATT_EMPTY, true));
    assert(pwr_batt_percent(PWR_REPEATS_STOP_LEVEL, false) == 5);
}

/* mouse fork: the power module's LEDs over the board's / Mouse Lock's, and the end of its blinks */
static void test_leds_overlay(void) {
    bool was = false, blue, orange;
    pwr_leds_t l = {0};
    blue = true; orange = false; /* nothing of its own: the colours pass, nothing ended */
    assert(!pwr_leds_overlay(&l, &was, &blue, &orange) && blue && !orange && !was);
    l.blue_busy = l.blue_on = true; /* slot blink: over a background orange (Mouse Lock, Caps Lock) */
    blue = false; orange = true;
    assert(!pwr_leds_overlay(&l, &was, &blue, &orange) && blue && !orange && was);
    l.blue_on = false; /* its dark phase: both dark */
    blue = true; orange = true;
    assert(!pwr_leds_overlay(&l, &was, &blue, &orange) && !blue && !orange);
    l.blue_busy = false; /* over: ended once */
    blue = false; orange = true;
    assert(pwr_leds_overlay(&l, &was, &blue, &orange) && orange && !blue && !was);
    assert(!pwr_leds_overlay(&l, &was, &blue, &orange));
    l.orange_busy = l.orange_on = true; /* forget blink: orange, blue off */
    blue = true; orange = false;
    assert(!pwr_leds_overlay(&l, &was, &blue, &orange) && orange && !blue);
    l.orange_busy = false;
    assert(pwr_leds_overlay(&l, &was, &blue, &orange));
    l.update = true; l.update_on = true; /* an update alone: orange, but not a blink (no end) */
    blue = true; orange = false;
    assert(!pwr_leds_overlay(&l, &was, &blue, &orange) && orange && !blue);
    l.update = false;
    assert(!pwr_leds_overlay(&l, &was, &blue, &orange));
    l.warn_busy = true; l.warn_on = false; l.orange_busy = true; l.orange_on = true; /* orange blink wins */
    orange = false;
    assert(!pwr_leds_overlay(&l, &was, &blue, &orange) && orange);
    l.warn_busy = l.orange_busy = false;
    assert(pwr_leds_overlay(&l, &was, &blue, &orange));
}

/* Mouse fork: start-up's blue is the slot number over Bluetooth, 1 s on over USB */
static void test_boot_leds(void) {
    assert(pwr_boot_shows_slot(false, false, false)); /* USB unplugged, switched on, woken: batteries */
    assert(pwr_boot_shows_slot(false, false, true));
    assert(!pwr_boot_shows_slot(false, true, false)); /* batteries inserted: turns off (orange) */
    assert(!pwr_boot_shows_slot(false, true, true));
    assert(!pwr_boot_shows_slot(true, false, false)); /* USB */
    assert(!pwr_boot_shows_slot(true, true, false));
    assert(pwr_boot_shows_slot(true, false, true)); /* USB power, Bluetooth selected */
    assert(pwr_boot_shows_slot(true, true, true));
}

/* The LEDs as shown (pwr_leds_overlay), one step per character */
static void slot_seq(pwr_blink_t *blue, pwr_blink_t *orange, char *seq, int steps) {
    bool was = false;
    for (int i = 0; i < steps; i++) {
        pwr_leds_t l = {0};
        l.blue_on = pwr_blink_step(blue);
        l.orange_on = pwr_blink_step(orange);
        l.blue_busy = pwr_blink_busy(blue);
        l.orange_busy = pwr_blink_busy(orange);
        bool b = false, o = false;
        (void)pwr_leds_overlay(&l, &was, &b, &o);
        assert(!(b && o));
        seq[i] = b ? 'b' : o ? 'o' : '.';
    }
    seq[steps] = 0;
}

/* Mouse fork: slots 1-4 blink blue n times, 5-8 orange once, then blue n - 4 times */
static void test_slot_blink(void) {
    static const char *const want[8] = {
        "bbb...........................", "bbb...bbb.....................", "bbb...bbb...bbb...............",
        "bbb...bbb...bbb...bbb.........", "ooo...bbb.....................", "ooo...bbb...bbb...............",
        "ooo...bbb...bbb...bbb.........", "ooo...bbb...bbb...bbb...bbb..."};
    char seq[40];
    for (uint8_t slot = 1; slot <= 8; slot++) {
        pwr_blink_t blue = {0}, orange = {0};
        pwr_slot_blink_start(&blue, &orange, slot, 3);
        slot_seq(&blue, &orange, seq, 30);
        assert(!strcmp(seq, want[slot - 1]));
        assert(!pwr_blink_busy(&blue) && !pwr_blink_busy(&orange));
    }
    // Every slot chosen at any step of any other slot's blinks shows as if chosen alone.
    for (uint8_t from = 1; from <= 8; from++) {
        for (uint8_t to = 1; to <= 8; to++) {
            for (int at = 1; at < 30; at++) {
                pwr_blink_t blue = {0}, orange = {0};
                pwr_slot_blink_start(&blue, &orange, from, 3);
                slot_seq(&blue, &orange, seq, at);
                pwr_slot_blink_start(&blue, &orange, to, 3);
                slot_seq(&blue, &orange, seq, 30);
                assert(!strcmp(seq, want[to - 1]));
            }
        }
    }
    // USB (blue 1 s) chosen during slot 7's orange: blue at once.
    pwr_blink_t blue = {0}, orange = {0};
    pwr_slot_blink_start(&blue, &orange, 7, 3);
    slot_seq(&blue, &orange, seq, 2);
    pwr_slot_blink_start(&blue, &orange, 1, 10);
    slot_seq(&blue, &orange, seq, 12);
    assert(!strcmp(seq, "bbbbbbbbbb.."));
    // The forget pattern (3 orange blinks) runs on over slot 2's blue; only its last blink ends.
    pwr_blink_start(&orange, 3, 3);
    pwr_slot_blink_start(&blue, &orange, 2, 3);
    slot_seq(&blue, &orange, seq, 13);
    assert(!strcmp(seq, "ooo...ooo...o"));
    pwr_slot_blink_start(&blue, &orange, 2, 3);
    slot_seq(&blue, &orange, seq, 12);
    assert(!strcmp(seq, "bbb...bbb..."));
}

int main(void) {
    test_slot_blink();
    test_boot_leds();
    test_leds_overlay();
    test_full_off();
    test_empty_off();
    test_battery();
    test_debounce();
    test_switch();
    test_blink();
    test_warn();
    test_auto_off();
    test_unlinked_off();
    test_unlinked_pairing();
    return 0;
}
