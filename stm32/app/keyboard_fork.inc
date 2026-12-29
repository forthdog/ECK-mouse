/* Mouse fork: keyboard.c's mouse lock, mouse jiggle, key turbo and Globe, included once by
 * keyboard.c (it uses that file's static state: s_active_keys, the layers) so upstream's file
 * only carries the hook calls. Not a separate translation unit: same code as before the move. */
#include "mousekey.h"
#include "turbo.h"
#include "usb_fork.h"

static void mouse_lock_toggle(TickType_t now);

/* The jiggle key: on (again); fork_handle_press then doesn't count that press as the user being back.
 * Key turbo armed or repeating: nothing (no jiggle with the turbo). No host taking reports: nothing,
 * no LED (owner, 2026-12-09; jiggle itself ends when the host goes) */
static bool s_jiggle_key_pressed;
static void jiggle_key(TickType_t now) {
    if (turbo_has_active() || !mousekey_host_awake()) return;
    mousekey_jiggle_on(now);
    s_jiggle_key_pressed = true;
}

/* Mouse lock, jiggle and Globe as keycodes (process_system_key) */
static bool fork_system_key(uint32_t key, bool pressed) {
    if (key == K_MOUSE_LOCK) { /* from a tap dance or combo; a real key press toggles in fork_press */
        if (pressed) mouse_lock_toggle(xTaskGetTickCount());
        return true;
    }
    if (key == K_MOUSE_LOCK_ON || key == K_MOUSE_LOCK_OFF) { /* likewise: a real press in fork_press */
        if (!pressed) return true;
        TickType_t now = xTaskGetTickCount();
        if ((key == K_MOUSE_LOCK_ON) != mousekey_locked()) mouse_lock_toggle(now);
        else if (key == K_MOUSE_LOCK_ON) mousekey_speed_show(now);
        else if (mousekey_host_awake()) mousekey_unlocked_show(now);
        return true;
    }
    if (key == K_MOUSE_JIGGLE) {
        if (pressed) jiggle_key(xTaskGetTickCount());
        return true;
    }
    if (key == K_GLOBE) { /* held as long as the key: the host decides tap or modifier */
        if (pressed && !mousekey_host_awake()) return true; /* no host: nothing (its release is harmless) */
        keyboard_send_key((uint16_t)((CONSUMER_AC_NEXT_KBD_LAYOUT & 0xFFFF) | KEY_CONSUMER_FLAG), pressed);
        return true;
    }
    return false;
}

/* ---- Mouse lock (K_MOUSE_LOCK, a toggle; or K_MOUSE_LOCK_ON, e.g. Fn+G, and K_MOUSE_LOCK_OFF, e.g.
 * Fn+B): until Esc, the toggle again or off, only the keys holding mouse
 * keycodes on the Fn layer (the selected system's: 1, or 3 in System 2), its arrows, Home, End, Page
 * Up and Page Down, modifiers and the base layer's Tab work, and Space (plain or SpaceFn's hold-tap)
 * is the left button;
 * every other key does nothing; that layer's ACCEL0 key toggles slow instead of holding it. No layer
 * changes, so releases go by what each press recorded.
 * Latch: with Fn held (the base layer's MO key; Fn itself sends nothing), the first mouse button
 * pressed (BTN1-5, Space too) stays down after its keys are released. While latched every other
 * button is ignored; that button again lets go (still locked), or, with Fn held within 1 s of
 * the latch (a double Fn + button), starts auto click on it (later, Fn + it lets go too). Auto click: the button clicks at the global speed's rate (Fn+A; mousekey.h); other
 * buttons are ignored and that button again stops it. Delete (the base layer's Backspace or
 * Delete) lets go of either and stays locked; Esc or the lock key lets go of either and unlocks. The Fn layer's jiggle key turns jiggle on, with Fn or without. ---- */
#define SYSTEM_2_BIT (1U << 2) /* System 2 keeps layer 2 on (board/indicators_system.c) */

/* The selected system's base layer (0, or 2 in System 2) and Fn layer (1, or 3) */
static uint8_t base_layer(void) {
    return ((layers_get_state() & SYSTEM_2_BIT) && layers_get_count() > 3) ? 2 : 0;
}
static uint8_t fn_layer(void) { return (uint8_t)(base_layer() + 1); }
static uint32_t lock_base_key(uint8_t row, uint8_t col) { return layers_lookup_key_on_layer(base_layer(), row, col); }
static bool fn_layer_on(void) { return (layers_get_state() & (1U << fn_layer())) != 0; }

static uint8_t s_lock_fn; /* Fn keys pressed during the lock and not yet released */
/* Keys the lock ignored and not yet released, a bit per column: the warning lights while any is held */
_Static_assert(NUM_COLS <= 32, "s_lock_ignored holds a row in 32 bits");
static uint32_t s_lock_ignored[NUM_ROWS];

static void mouse_lock_toggle(TickType_t now) {
    if (!mousekey_locked()) {
        if (!mousekey_host_awake()) return; /* no host: not locked, no LED */
        s_lock_fn = 0;
        turbo_stop(now, false); /* one at a time: the lock's keys aren't the turbo's */
    }
    mousekey_lock_set(!mousekey_locked(), now);
}

/* ---- Key turbo (keys/turbo.h): the turbo key arms it and the next ordinary key (Fn released)
 * repeats, at the global mouse speed's rate (Fn+A); Esc stops it, armed or repeating. Other keys
 * type as usual while a key repeats; pressing the repeating key itself hands it back to that key
 * until released. True: the press is the turbo's (nothing is sent, nor at its release). ---- */
static bool lock_shortcut_mods(void);

/* The key a press repeats: an ordinary key, or the tap of a hold-tap (SpaceFn: Space); 0 if none */
static uint8_t turbo_key_of(uint32_t key) {
    if ((key & 0xFF000000) == KIND_HT) key &= 0xFF;
    return turbo_key_ok(key) ? (uint8_t)key : 0;
}

static bool turbo_filter(uint8_t row, uint8_t col, uint32_t key, TickType_t now) {
    /* Cmd, Ctrl or Option held: shortcuts, as in the lock (Cmd + Option + Esc, Cmd + C while armed);
     * the repeats are paused meanwhile (shortcut_pause), armed stays armed */
    if (lock_shortcut_mods()) return false;
    uint32_t base = lock_base_key(row, col);
    if (key == HID_KEY_ESCAPE || base == HID_KEY_ESCAPE) {
        turbo_stop(now, true); /* blue flashes twice */
        return true;
    }
    uint8_t code = turbo_key_of(key);
    if (!turbo_armed()) {
        if (code == turbo_target()) turbo_hold(true, now); /* typed as usual; the turbo waits */
        return false;
    }
    if (!code) return false; /* can't repeat (Fn, modifiers, mouse, media, the lock key):
                              * works as usual, still armed (jiggle: nothing) */
    turbo_start(code, now);  /* SpaceFn too: chosen at once, as Space */
    return true;             /* the chosen key: not typed */
}

static bool is_mouse_button(uint32_t k) { return k >= K_MS_BTN1 && k <= (KIND_MOUSE | 0xD5); }

#define LATCH_AUTO_MS 1000U /* Fn + the latched button within this of the latch: auto click */
static TickType_t s_latch_at;   /* when the latch started */

/* The latch: a button key while locked; K_NULL when the latch takes it */
static uint32_t mouse_lock_button(uint32_t button, bool fn_held, TickType_t now) {
    uint32_t clicking = mousekey_autoclicking(), latched = mousekey_latched();
    if (clicking) {
        if (button == clicking) mousekey_lock_free(now); /* that button: stop (blue x2, as Delete) */
        return K_NULL;                                                       /* others: ignored */
    }
    if (latched) {
        if (button == latched) {
            /* with Fn within 1 s of the latch: auto click on it (its first press is the latch's, no
             * extra report); else (later, or without Fn) let go, blue twice as Delete */
            if (fn_held && (TickType_t)(now - s_latch_at) < pdMS_TO_TICKS(LATCH_AUTO_MS)) {
                mousekey_autoclick(button, now);
                mousekey_latch(0);
            } else {
                mousekey_lock_free(now);
            }
        }
        return K_NULL;                                                      /* others: ignored */
    }
    if (!fn_held) return button;
    s_latch_at = now;
    mousekey_latch_start(button, s_latch_at); /* its 500 ms flash at once */
    return K_NULL;
}

/* Space, plain or the tap of a hold-tap (SpaceFn: LT(1, Space)) */
static bool is_space(uint32_t k) {
    return k == HID_KEY_SPACE || ((k & 0xFF000000) == KIND_HT && (k & 0xFF) == HID_KEY_SPACE);
}

/* Arrows, Home, End, Page Up and Page Down (HID 0x4A-0x52 without Delete 0x4C) */
static bool is_nav_key(uint32_t k) { return k >= HID_KEY_HOME && k <= HID_KEY_ARROW_UP && k != HID_KEY_DELETE; }

static void lock_ignored(uint8_t row, uint8_t col, TickType_t now) {
    if (row >= NUM_ROWS || col >= NUM_COLS || (s_lock_ignored[row] & (1UL << col))) return;
    s_lock_ignored[row] |= 1UL << col;
    mousekey_lock_warn(true, now);
}

static uint32_t mouse_lock_key(uint8_t row, uint8_t col, uint32_t key, TickType_t now) {
    uint32_t base = lock_base_key(row, col);
    if ((base & 0xFF000000) == KIND_MO) {                                  /* Fn: held for the latch */
        if (s_lock_fn < UINT8_MAX) s_lock_fn++;
        mousekey_fast(true);                                                /* and the cursor goes fast */
        return K_NULL;
    }
    if (base == HID_KEY_BACKSPACE || base == HID_KEY_DELETE) {            /* Delete: end latch / auto click */
        mousekey_lock_free(now);                                            /* still locked; blue x2 */
        return K_NULL;
    }
    /* Fn pressed during the lock, or still held from before it (its layer is on) */
    bool fn_held = s_lock_fn || fn_layer_on();
    uint32_t fn = layers_lookup_key_on_layer(fn_layer(), row, col);
    if (fn == K_MOUSE_JIGGLE) {                                            /* jiggle: with Fn or not */
        jiggle_key(now);
        return K_NULL;
    }
    if (fn == K_MS_ACCEL0) {                                               /* slow: a toggle while locked */
        mousekey_slow_toggle(now);
        return K_NULL;
    }
    if (is_mouse_button(fn)) return mouse_lock_button(fn, fn_held, now);
    if ((fn & 0xFF000000) == KIND_MOUSE) return fn;
    if (is_space(base)) return mouse_lock_button(K_MS_BTN1, fn_held, now); /* Space: left button, no hold-tap */
    if (base == HID_KEY_TAB || base == HID_KEY_ENTER) return base;          /* Tab (with Cmd: app switching), Enter */
    if (is_nav_key(fn)) return fn;                                          /* the Fn layer's arrows, Home... */
    if (is_nav_key(key) || (key >= 0xE0 && key <= 0xE7)) return key;      /* and modifiers */
    /* Globe, as a modifier: held, the lock steps aside as for Cmd (owner, 2026-12-05) */
    if (key == K_GLOBE || (fn_held && events_map_key(row, col, fn) == K_GLOBE)) return K_GLOBE;
    if (fn == K_MOUSE_LOCK_ON) {                                           /* on: still locked, the speed */
        mousekey_speed_show(now);
        return K_NULL;
    }
    if (fn == K_MOUSE_LOCK || fn == K_MOUSE_LOCK_OFF || base == K_ESC)
        mousekey_lock_set(false, now);                                      /* the lock key, off or Esc: unlock */
    else
        lock_ignored(row, col, now);                                      /* ignored: "still locked" while held */
    return K_NULL;
}

/* Cmd, Ctrl, Option or Globe held (not Shift): the lock steps aside for shortcuts, and key turbo
 * and auto click pause (keyboard_check), so their presses never become Cmd + Q or Cmd + click */
static bool lock_shortcut_mods(void) {
    for (uint8_t r = 0; r < NUM_ROWS; r++)
        for (uint8_t c = 0; c < NUM_COLS; c++) {
            uint32_t k = s_active_keys[r][c];
            if ((k >= 0xE0 && k <= 0xE7 && k != 0xE1 && k != 0xE5) || k == K_GLOBE) return true;
        }
    return false;
}

/* With a shortcut modifier held the lock steps aside: keys are what they are outside it, the Fn
 * layer's with Fn held (Cmd + Fn + H: Cmd + right click), the base layer's without (Cmd + W,
 * Cmd + Space, Cmd + Option + Esc). Fn itself still goes to the lock (latch count, fast). */
static uint32_t lock_shortcut_key(uint8_t row, uint8_t col) {
    uint32_t k = layers_lookup_key_on_layer(s_lock_fn || fn_layer_on() ? fn_layer() : base_layer(), row, col);
    return k ? events_map_key(row, col, k) : k; /* the DIP modes, as outside (Globe only in Mac mode) */
}

/* Globe held (a key that pressed Globe and is still down): a key whose Fn-layer key is an arrow
 * sends that arrow without Fn ([ ; ' / by default; owner, 2026-12-04). Other keys are unchanged,
 * so Globe + E stays Globe + E. Mapped at the press, like every key. */
bool keyboard_globe_held(void) { /* also lights blue while held (indicators_system.c) */
    for (uint8_t r = 0; r < NUM_ROWS; r++)
        for (uint8_t c = 0; c < NUM_COLS; c++)
            if (s_active_keys[r][c] == K_GLOBE) return true;
    return false;
}
static uint32_t globe_arrow(uint8_t row, uint8_t col, uint32_t key) {
    if (fn_layer_on() || !keyboard_globe_held()) return key;
    uint32_t fn = layers_lookup_key_on_layer(fn_layer(), row, col);
    return (fn == K_UP || fn == K_DOWN || fn == K_LEFT || fn == K_RIGHT) ? fn : key;
}

/* fork_handle_press's time, for fork_press: keyboard.c's handle_press must only be reached
 * through fork_handle_press (an upstream merge adding a handle_press call must call that instead) */
static TickType_t s_press_now;

/* In handle_press, after the layer lookup: true when the press is done (nothing more to send) */
static bool fork_press(uint8_t row, uint8_t col, uint32_t *keyp) {
    TickType_t now = s_press_now;
    uint32_t key = *keyp;
    mousekey_activity(now); /* any key press: input, the jiggle waits */
    bool locked = mousekey_locked();
    /* No host takes reports (USB unplugged or asleep, Bluetooth not connected): key turbo and Globe
     * don't start and show nothing; the press sends nothing, nor its release (owner, 2026-12-09).
     * The lock and jiggle keys: mouse_lock_toggle, jiggle_key */
    if ((key == K_KEY_TURBO || key == K_GLOBE) && !mousekey_host_awake()) {
        keyboard_record_pressed_key(row, col, K_NULL);
        return true;
    }
    if (!locked) key = globe_arrow(row, col, key);
    if (!locked && (key == K_KEY_TURBO || ((turbo_armed() || turbo_target()) && turbo_filter(row, col, key, now)))) {
        if (key == K_KEY_TURBO) turbo_arm(now);
        keyboard_record_pressed_key(row, col, K_NULL); /* nothing sent, nor at its release */
        return true;
    }
    /* Lock on / off pressed (Fn held, or on the base layer; shortcut modifiers or not): the state
     * it names. On while locked shows the speed (owner, 2026-12-15: G in the lock, Fn or not, no
     * longer unlocks); off while unlocked shows the unlock's blue all the same (no host: nothing).
     * Nothing sent, nor at its release. Locked without Fn, the Fn layer's on / off come through
     * mouse_lock_key */
    if (key == K_MOUSE_LOCK_ON || key == K_MOUSE_LOCK_OFF) {
        if (key == K_MOUSE_LOCK_ON && locked) mousekey_speed_show(now);
        else if (key == K_MOUSE_LOCK_ON || locked) mouse_lock_toggle(now);
        else if (mousekey_host_awake()) mousekey_unlocked_show(now);
        keyboard_record_pressed_key(row, col, K_NULL);
        return true;
    }
    /* Locked with Cmd, Ctrl or Option held: a shortcut, as outside the lock (Fn still the lock's) */
    bool shortcut = locked && key != K_MOUSE_LOCK && (key & 0xFF000000) != KIND_MO && lock_shortcut_mods();
    if (shortcut) {
        key = globe_arrow(row, col, lock_shortcut_key(row, col)); /* Globe + [ : an arrow, as outside */
        if (key == K_KEY_TURBO) key = K_NULL; /* the turbo stays off while locked */
    }
    if (key == K_MOUSE_LOCK || (locked && !shortcut)) {
        if (key == K_MOUSE_LOCK) mouse_lock_toggle(now);
        else key = mouse_lock_key(row, col, key, now);
        if (key == K_MOUSE_LOCK || key == K_NULL) { /* nothing to send; its release does nothing either */
            keyboard_record_pressed_key(row, col, K_NULL);
            return true;
        }
    }
    *keyp = key;
    return false;
}

/* ---- Hold repeat (owner, 2026-12-25): an arrow, Page Up, Page Down, Backspace or Delete held for
 * HOLD_REPEAT_MS is released and pressed over and over at the standard rate (keys/repeat.h) until
 * let go. The slow speed (Fn+A) is its off switch: the host repeats the key (Fn+A while it runs is
 * another key, which ends it). Shift and Fn may come and go meanwhile; any other key pressed ends
 * it (that key held again starts it), and with Cmd, Ctrl, Option or Globe held it doesn't start:
 * those are left to the host's own repeat. No other setting and no LED.
 * Space too, but only as SpaceFn's quick tap (tapped, then held; owner, 2026-12-29): held at once it
 * is Fn, and a plain Space key is left alone. ---- */
#define HOLD_REPEAT_MS 250U
static uint8_t s_hr_key;     /* HID code held, 0: none */
static bool s_hr_down;       /* the host has it down */
static bool s_hr_on;         /* HOLD_REPEAT_MS over: repeating */
static TickType_t s_hr_at;   /* when it was pressed */
static repeat_t s_hr;        /* the presses' rhythm */

static bool hold_repeat_ok(uint32_t key) {
    return key == HID_KEY_BACKSPACE || key == HID_KEY_DELETE || key == HID_KEY_PAGE_UP ||
           (key >= HID_KEY_PAGE_DOWN && key <= HID_KEY_ARROW_UP); /* Page Down and the arrows */
}

static void hold_repeat_send(bool down) {
    if (down == s_hr_down) return;
    s_hr_down = down;
    usb_process_key(s_hr_key, down);
}

static void hold_repeat_start(uint32_t key) {
    if (mousekey_slow() || lock_shortcut_mods() || !mousekey_host_awake()) return;
    s_hr_key = (uint8_t)key;
    s_hr_down = true;
    s_hr_on = false;
    s_hr_at = xTaskGetTickCount();
}

/* An ordinary key about to be sent (process_matrix_action, step 9: after key overrides, tap dances
 * and the rest, so what repeats is what the host got). Let go between two presses, the key is up
 * already and its own release changes nothing */
static void hold_repeat_key(uint32_t key, bool pressed) {
    if (pressed) {
        if (hold_repeat_ok(key)) hold_repeat_start(key);
    } else if (key == s_hr_key) {
        s_hr_key = 0;
    }
}

/* A hold-tap's quick tap (keys/hold_tap.c), about to send its tap key: Space */
void keyboard_hold_repeat(uint8_t keycode, bool pressed) {
    if (keycode != HID_KEY_SPACE) return;
    if (pressed) hold_repeat_start(keycode);
    else if (keycode == s_hr_key) s_hr_key = 0;
}

/* Before a key press is handled: it ends the repeat, unless it is Shift or Fn. The held key goes
 * back down first, as it is on the keyboard; not for a modifier (Cmd + Backspace by accident) */
static void hold_repeat_other(uint32_t key) {
    if (!s_hr_key || key == HID_KEY_SHIFT_LEFT || key == HID_KEY_SHIFT_RIGHT || (key & 0xFF000000) == KIND_MO) return;
    if (!(key >= 0xE0 && key <= 0xE7) && key != K_GLOBE) hold_repeat_send(true);
    s_hr_key = 0;
}

static TickType_t hold_repeat_check(TickType_t now) {
    if (!mousekey_host_awake()) s_hr_key = 0; /* the host went: held again, it starts again */
    if (!s_hr_key) return portMAX_DELAY;
    if (!s_hr_on) {
        TickType_t hold = pdMS_TO_TICKS(HOLD_REPEAT_MS), t = now - s_hr_at;
        if (t < hold) return hold - t;
        s_hr_on = true;
        repeat_start(&s_hr, now); /* its first half: still the key's own press */
    }
    TickType_t left;
    hold_repeat_send(repeat_step(&s_hr, now, &left));
    return left;
}

static void handle_press(uint8_t row, uint8_t col, bool batched);

/* A key press. Jiggle on: any key pressed ends it (the user is back), after the key does what it
 * does; Fn (a layer key) does not, nor a press that reached the jiggle key (it only turns it on).
 * The turbo key ends it silently: the turbo's LED is on, and no jiggle runs with the turbo */
static void fork_handle_press(uint8_t row, uint8_t col, bool batched) {
    bool jiggling = mousekey_jiggling();
    uint32_t key = layers_lookup_key(row, col);
    TickType_t now = xTaskGetTickCount();
    s_jiggle_key_pressed = false;
    s_press_now = now;
    hold_repeat_other(key);
    handle_press(row, col, batched);
    if (jiggling && !s_jiggle_key_pressed && (key & 0xFF000000) != KIND_MO) {
        if (turbo_has_active()) mousekey_jiggle_off();
        else mousekey_jiggle_stop(now);
    }
}

static TickType_t s_release_now; /* fork_release_start's time, for fork_release_end */

/* In handle_release, before the action: the lock's warning key and swallowed Fn keys */
static void fork_release_start(uint8_t row, uint8_t col, uint32_t key) {
    TickType_t now = xTaskGetTickCount();
    s_release_now = now;
    if (row < NUM_ROWS && col < NUM_COLS && (s_lock_ignored[row] & (1UL << col))) { /* the warning's key */
        s_lock_ignored[row] &= ~(1UL << col);
        mousekey_lock_warn(false, now);
    }
    if (key == K_NULL && s_lock_fn) { /* an Fn key the lock swallowed: no longer held */
        if ((lock_base_key(row, col) & 0xFF000000) == KIND_MO && !--s_lock_fn)
            mousekey_fast(false);
    }
}

/* In handle_release, after the action: the turbo's key again */
static void fork_release_end(uint32_t key) {
    if (turbo_target() && turbo_key_of(key) == turbo_target()) turbo_hold(false, s_release_now); /* the turbo's again */
}

static void shortcut_pause(TickType_t now) {
    bool held = lock_shortcut_mods();
    turbo_pause(held, now);
    mousekey_autoclick_pause(held, now);
}

/* keyboard_check: mouse keys', key turbo's and hold repeat's timeouts */
static TickType_t fork_check_timeouts(TickType_t now, TickType_t next_deadline) {
    TickType_t r;
    if (mousekey_has_active() && (r = mousekey_check_timeouts(now)) < next_deadline)
        next_deadline = r;
    if (turbo_has_active() && (r = turbo_check_timeouts(now)) < next_deadline)
        next_deadline = r;
    if ((r = hold_repeat_check(now)) < next_deadline)
        next_deadline = r;
    return next_deadline;
}
