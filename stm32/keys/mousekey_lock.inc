/* Mouse lock: state, latch, auto click and the lock's LEDs. Part of mousekey.c (one translation
 * unit, so its static helpers stay inlined): #included at its end, never compiled on its own. */

/* ---- Mouse lock: state and LED (the key filtering is in app/keyboard.c) ---- */
/* The lock / unlock sequence: lock orange 500 ms (then the speed); unlock blue 500 ms, then dark.
 * Unlike power-off's orange and power-on's / USB's blue (1 s each). */
#define LOCK_SEQ_MS 500U
#define LOCK_BLINK_MS 100U  /* the periodic flashes: on and off halves (as every N-flash pattern) */
#define LOCK_ENTRY_GAP_MS 500U /* dark between the lock's orange and its first speed flash (claude.130; was 200 ms) */
#define LOCK_FLASH_MS 1500U /* one flash (two while slow) every 1.5 s (claude.129; was 2 s) */
/* While a button is latched: one 300 ms flash every 1 s (owner, 2026-12-06, claude.109; was 500 ms
 * every 2 s, not noticeable enough) */
#define LOCK_LATCHED_MS 300U
#define LOCK_LATCHED_PERIOD_MS 1000U

static bool s_lock_shown; /* the unlock sequence may still be running */
static TickType_t s_lock_at;   /* the lock / unlock sequence's start */
static TickType_t s_flash_at;  /* the periodic flash's period starts here, with a flash; dark before it */

/* Keys the lock ignores (mousekey_lock_warn): orange lit only while any is held, no minimum (owner,
 * 2026-12-06, claude.108; was at least 200 ms from the last press). Afterwards the periodic flash pauses
 * LOCK_PAUSE_MS (mousekey_lock_pause), so the two never run into each other. */
#define LOCK_PAUSE_MS 1000U /* after a one-off pattern: no periodic flash for this long, then one at once */
static uint8_t s_warn_held; /* ignored keys held */

/* Ticks a is before b (wrap-safe) */
static bool before(TickType_t a, TickType_t b) { return (int32_t)(a - b) < 0; }

void mousekey_lock_set(bool on, TickType_t now) {
    if (s_jiggle_blink.at != now) s_jiggle_blink.n = 0; /* Delete's flashes; not a jiggle this key press stopped */
    s_warn_held = 0;
    s_fast = false;
    if (!on) { mousekey_latch(0); mousekey_autoclick(0, now); } /* unlocking ends both */
    s_lock_in = now;
    s_mouse_locked = on; /* the global slow speed carries over both ways */
    s_shot.n = 0;
    s_lock_shown = true;
    s_lock_at = now;
    /* the speed right after the sequence, 500 ms dark between (not one longer orange) */
    s_flash_at = now + pdMS_TO_TICKS(LOCK_SEQ_MS + LOCK_ENTRY_GAP_MS);
}

bool mousekey_locked(void) { return s_mouse_locked; }

/* Not locked: the unlock's blue 500 ms all the same (the lock-off key; owner, 2026-12-15) */
void mousekey_unlocked_show(TickType_t now) {
    if (s_mouse_locked) return;
    s_lock_shown = true;
    s_lock_at = now;
}

void mousekey_fast(bool on) { s_fast = on && s_mouse_locked; }
bool mousekey_fast_on(void) { return s_fast; }

/* K_MS_BTN1-5's bit, or 0 */
static uint8_t button_bit(uint32_t button) {
    uint8_t code = (uint8_t)button;
    if ((button & 0xFF000000) == KIND_MOUSE && code >= 0xD1 && code < 0xD1 + MK_BUTTONS)
        return (uint8_t)(1U << (code - 0xD1));
    return 0;
}

static uint32_t bit_button(uint8_t bits) {
    for (uint8_t n = 0; n < MK_BUTTONS; n++)
        if (bits & (1U << n)) return KIND_MOUSE | (uint32_t)(0xD1 + n);
    return 0;
}

void mousekey_latch(uint32_t button) {
    uint8_t before = buttons();
    s_latched = button_bit(button);
    if (buttons() != before) send(false, false);
}

void mousekey_latch_start(uint32_t button, TickType_t now) {
    mousekey_latch(button);
    s_lock_in = now;
    if (!s_mouse_locked || !s_latched) return;
    /* the latched flash at once (after 100 ms dark, as every one-off), whatever pause runs, then every 1 s */
    s_flash_at = now + pdMS_TO_TICKS(LOCK_BLINK_MS);
}

uint32_t mousekey_latched(void) { return bit_button(s_latched); }

/* Left alone (no key, no mouse key held, no auto click; jiggle doesn't count): a latch lets go after
 * LATCH_IDLE_MS, blue twice as Delete, since a button held on the host should not be forgotten
 * (owner's choice: 60 s); the lock itself ends after LOCK_IDLE_MS, as by its key: blue 500 ms
 * (owner, 2026-12-14). Both from the last input. */
#define LATCH_IDLE_MS 60000U
#define LOCK_IDLE_MS (15U * 60U * 1000U)
static TickType_t lock_check(TickType_t now) {
    if (!s_mouse_locked) return portMAX_DELAY;
    if (s_move || s_wheel || s_buttons || s_auto) s_lock_in = now; /* in use */
    TickType_t t = now - s_lock_in;
    if (s_latched && t >= pdMS_TO_TICKS(LATCH_IDLE_MS)) mousekey_lock_free(now);
    TickType_t idle = pdMS_TO_TICKS(s_latched ? LATCH_IDLE_MS : LOCK_IDLE_MS);
    if (t < idle) return idle - t;
    mousekey_lock_set(false, now);
    return portMAX_DELAY;
}

void mousekey_lock_free(TickType_t now) {
    if (!s_latched && !s_auto) return; /* nothing to end: no flashes */
    mousekey_autoclick(0, now);
    mousekey_latch(0);
    stop_flash(now);
}

/* Auto click from now, starting with a click (paused or stopped: the button up); a report if the
 * buttons differ from `before` */
static void auto_from(TickType_t now, uint8_t before) {
    repeat_start(&s_ac, now);
    auto_phase(now);
    if (buttons() != before) send(false, false);
}

void mousekey_autoclick(uint32_t button, TickType_t now) {
    uint8_t before = buttons();
    bool was = s_auto != 0;
    s_auto = button_bit(button);
    if (was && !s_auto) mousekey_lock_pause(now); /* stopped: its pattern ends now */
    auto_from(now, before);
}

uint32_t mousekey_autoclicking(void) { return bit_button(s_auto); }

void mousekey_autoclick_pause(bool paused, TickType_t now) {
    if (paused == s_auto_paused) return;
    s_auto_paused = paused;
    if (s_auto) auto_from(now, buttons()); /* paused: up; released: from then, starting with a press */
}

bool mousekey_slow(void) { return s_slow; }
void mousekey_speed_reset(void) {
    s_slow = s_jiggle = s_auto_paused = false;
    s_shot.n = 0;
    s_jiggle_blink.n = 0;
}

/* The speed once at once (one flash standard, two slow), locked or not; locked, then the pause */
void mousekey_speed_show(TickType_t now) {
    s_warn_held = 0;
    blink_then_pause(&s_shot, s_slow ? 2 : 1, now);
}

void mousekey_slow_toggle(TickType_t now) {
    s_slow = !s_slow;
    mousekey_speed_show(now); /* the new speed */
}

/* A key the lock ignores, pressed (down) or released: the warning lights while any is held, then
 * the pause. */
void mousekey_lock_warn(bool down, TickType_t now) {
    if (!down) {
        if (s_warn_held && !--s_warn_held) mousekey_lock_pause(now);
    } else if (s_mouse_locked && s_warn_held < UINT8_MAX) {
        s_warn_held++;
    }
}

/* After a one-off pattern in the lock (warning, Delete's flashes, auto click or
 * jiggle ending, the slow toggle, jiggle flashes), from its end: no periodic flash for
 * LOCK_PAUSE_MS (1 s since claude.111; was 2 s), then one at once and the 1.5 s period from there.
 * A longer pause wins. */
void mousekey_lock_pause(TickType_t from) {
    if (!s_mouse_locked) return;
    TickType_t until = from + pdMS_TO_TICKS(LOCK_PAUSE_MS);
    if (before(s_flash_at, until)) s_flash_at = until;
}

/* The lock's orange after the sequence and Delete's flashes, in priority order; *left: ticks to
 * its next change. */
static bool lock_orange(TickType_t now, TickType_t *left) {
    bool on;
    if (s_warn_held) return true; /* an ignored key held: until the last release */
    if (repeat_blink(&s_shot, now, &on, left)) return on; /* the slow toggle's new speed, once */
    if (before(now, s_flash_at)) { *left = s_flash_at - now; return false; } /* after a one-off pattern */
    /* one flash every 1.5 s, two while slow, for as long as the lock lasts (owner's choice); latched:
     * one longer flash every 1 s whatever the speed (the held button is what it shows) */
    TickType_t lit = pdMS_TO_TICKS(s_latched ? LOCK_LATCHED_MS : LOCK_BLINK_MS);
    TickType_t period = pdMS_TO_TICKS(s_latched ? LOCK_LATCHED_PERIOD_MS : LOCK_FLASH_MS);
    TickType_t t = (now - s_flash_at) % period, second = pdMS_TO_TICKS(2U * LOCK_BLINK_MS);
    s_flash_at = now - t; /* never so old that it looks ahead */
    if (s_slow && !s_latched) {
        if (t < second) period = second;
        else { t -= second; period -= second; }
    }
    on = t < lit;
    *left = (on ? lit : period) - t;
    return on;
}

/* Both colours and the next change in one pass (each pattern's end, and the pause it starts, is
 * found once per update) */
bool mousekey_lock_leds(TickType_t now, mousekey_lock_leds_t *o) {
    TickType_t left = portMAX_DELAY, j = jiggle_led_timeout(now);
    bool on = false;
    o->orange_shown = o->blue_shown = o->orange = o->blue = false;
    TickType_t t = now - s_lock_at, seq = pdMS_TO_TICKS(LOCK_SEQ_MS);
    if (t >= seq && !s_mouse_locked) s_lock_shown = false; /* the unlock sequence is over */
    if (s_lock_shown && t < seq) { /* lock: orange 500 ms; unlock: blue 500 ms */
        o->orange_shown = o->blue_shown = true;
        o->orange = s_mouse_locked;
        o->blue = !s_mouse_locked;
        left = seq - t;
    } else if (!s_lock_shown) { /* not locked: only the slow toggle's flashes */
        o->orange_shown = repeat_blink(&s_shot, now, &on, &left);
        o->orange = on;
    } else if (s_auto) { /* auto click: orange for the first 10 ms of each click, nothing else (paused: dark) */
        o->orange_shown = o->blue_shown = true;
        if (!s_auto_paused) o->orange = repeat_lit(&s_ac, now, &left);
    } else {
        o->orange_shown = true;
        o->orange = lock_orange(now, &left);
    }
    o->left = left < j ? left : j;
    return o->orange_shown || o->blue_shown;
}

/* The host: the lock (its latch and auto click with it) and jiggle end without their own patterns,
 * and the global speed is standard again (owner, 2026-12-09) */
#define HOST_SWITCH_MS 5000U /* a host lost this soon after a host switch: the switch's, not shown */
static bool s_host_switch;
static TickType_t s_host_switch_at;

static void host_end(TickType_t now) {
    if (s_mouse_locked) {
        mousekey_lock_set(false, now);
        s_lock_shown = false; /* no unlock sequence */
    }
    s_jiggle = false;
    s_slow = false;
    s_shot.n = 0; /* a slow toggle's flashes, if any */
}

/* A host took reports and none does now (platform/indicators_system_fork.inc, at that change only):
 * they end, and blue flashes twice, whether anything ran or not (owner, 2026-12-09); not when a
 * host switch (Fn+Ctrl: slot, pairing, USB) caused it */
void mousekey_host_lost(TickType_t now) {
    host_end(now);
    if (s_host_switch && now - s_host_switch_at < pdMS_TO_TICKS(HOST_SWITCH_MS)) return;
    s_host_switch = false;
    stop_flash(now);
}

/* A host switch (hybrid/hybrid_ble_fork.inc): they end silently, and the loss it causes shows nothing */
void mousekey_host_switch(TickType_t now) {
    host_end(now);
    s_host_switch = true;
    s_host_switch_at = now;
}
