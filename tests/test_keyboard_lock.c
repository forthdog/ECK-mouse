/* Mouse lock in app/keyboard.c: keys held across lock and unlock always get their release, and a
 * mouse button or movement held while unlocking stops when its key is released. keyboard.c and
 * mousekey.c are included with stubs for the rest of the firmware; layers are a fixed 2x3 keymap. */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define EC_SETTINGS_H /* v0.10.0: keyboard.c includes it; declare only what it calls */
#include <stdint.h>
uint8_t eck_get_system(void);
#include "keyboard.c"
#include "lock_leds_compat.h"
#include "mousekey.c"
#include "turbo.c"
#include "repeat.c"

/* A time for a timeout check: the mock clock follows it, so time only moves forward */
static TickType_t at(TickType_t t) {
    if ((int32_t)(t - g_mock_ticks) > 0) g_mock_ticks = t;
    return t;
}

/* Keymap (mocks/config.h: 2 rows x 3 cols): layer 0 base, layer 1 Fn */
enum { POS_J, POS_G, POS_ESC, POS_K, POS_E, POS_CTRL };
static uint32_t base[6] = {HID_KEY_J, HID_KEY_G, HID_KEY_ESCAPE, HID_KEY_K, HID_KEY_E, HID_KEY_CONTROL_LEFT};
static uint32_t fnl[6] = {K_MS_BTN1, K_MOUSE_LOCK, K_NULL, K_NULL, K_MS_UP, K_NULL};
static bool fn_on;
TickType_t g_mock_ticks;

uint32_t layers_lookup_key_on_layer(uint8_t layer, uint8_t row, uint8_t col) {
    const uint32_t *l = (layer & 1) ? fnl : base;
    uint32_t k = l[row * NUM_COLS + col];
    return k == K_NULL && (layer & 1) ? base[row * NUM_COLS + col] : k;
}
uint32_t layers_lookup_key(uint8_t row, uint8_t col) { return layers_lookup_key_on_layer(fn_on ? 1 : 0, row, col); }
uint16_t layers_get_state(void) { return (uint16_t)(1U | (fn_on ? 2U : 0U)); }
uint8_t layers_get_count(void) { return 4; }
uint8_t layers_get_active(void) { return fn_on ? 1 : 0; }
void layers_on(uint8_t l) { (void)l; }
void layers_off(uint8_t l) { (void)l; }
void layers_toggle(uint8_t l) { (void)l; }
/* v0.10.0 layer API (TO, DF, Layer Up/Down, System): not used by these tests */
uint16_t layers_get_persistent_state(void) { return 1U; }
void layers_set_state(uint16_t state) { (void)state; }
void layers_step(bool up) { (void)up; }
uint16_t layers_get_default(void) { return 1U; }
void layers_set_default(uint8_t l) { (void)l; }
uint8_t eck_get_system(void) { return 0; }

/* Host side: which HID keys are down, and the last mouse report */
static bool s_down[256];
static int s_key_events;
static uint8_t s_buttons_sent;
static uint16_t s_consumer; /* the consumer usage held, 0 when released */
void usb_process_key(uint16_t keycode, bool pressed) {
    if (keycode & KEY_CONSUMER_FLAG) {
        s_consumer = pressed ? (uint16_t)(keycode & ~KEY_CONSUMER_FLAG) : 0;
        s_key_events++;
        return;
    }
    s_down[keycode & 0xFF] = pressed;
    s_key_events++;
}
void usb_process_batched_key(uint16_t keycode, bool pressed) { usb_process_key(keycode, pressed); }
void usb_flush_batched_keys(void) {}
void usb_process_modifiers(uint8_t mod_mask, bool pressed) { (void)mod_mask; (void)pressed; }
void usb_process_key_with_modifiers(uint8_t mod_mask, uint8_t keycode, bool pressed) { (void)mod_mask; usb_process_key(keycode, pressed); }
void usb_process_mouse(uint8_t buttons, int8_t x, int8_t y, int8_t wheel, int8_t pan) {
    (void)x; (void)y; (void)wheel; (void)pan;
    s_buttons_sent = buttons;
}
void usb_suppress_mods(uint8_t mod_mask) { (void)mod_mask; }

/* The rest: nothing to do here */
void platform_bootloader_jump(void) {}
bool events_process_key(uint32_t key, bool pressed) { (void)key; (void)pressed; return false; }
bool events_matrix_change(uint8_t row, uint8_t col, bool pressed) { (void)row; (void)col; (void)pressed; return false; }
uint32_t events_map_key(uint8_t row, uint8_t col, uint32_t key) { (void)row; (void)col; return key; }
bool macros_process_key(uint32_t key, bool pressed) { (void)key; (void)pressed; return false; }
bool oneshot_process_event(uint32_t key, bool pressed) { (void)key; (void)pressed; return false; }
void oneshot_on_key_press(uint32_t key) { (void)key; }
void oneshot_on_key_release(void) {}
static bool s_quick_tap; /* a hold-tap's press is its quick tap, as hold_tap.c sends it */
bool hold_tap_process_event(uint8_t row, uint8_t col, uint32_t key, bool pressed) {
    (void)row; (void)col;
    if (!s_quick_tap || (key & 0xFF000000) != KIND_HT) return false;
    keyboard_hold_repeat((uint8_t)key, pressed);
    keyboard_send_key((uint8_t)key, pressed);
    return true;
}
void hold_tap_permissive_resolve(uint8_t row, uint8_t col) { (void)row; (void)col; }

QueueHandle_t matrix_queue;
void keyboard_platform_init(void) {}
void keyboard_platform_tick(TickType_t now) { (void)now; }
TickType_t keyboard_platform_timeout(void) { return portMAX_DELAY; }
void hold_tap_init(void) {}
TickType_t hold_tap_check_timeouts(TickType_t now) { (void)now; return portMAX_DELAY; }
bool hold_tap_has_active(void) { return false; }
void via_init(void) {}
void oneshot_init(void) {}
TickType_t oneshot_check_timeouts(TickType_t now) { (void)now; return portMAX_DELAY; }
bool oneshot_has_active(void) { return false; }
void layers_init(void) {}
TickType_t macros_check_timeouts(TickType_t now) { (void)now; return portMAX_DELAY; }
bool macros_has_active(void) { return false; }

static void press(int pos) { fork_handle_press((uint8_t)(pos / NUM_COLS), (uint8_t)(pos % NUM_COLS), false); }
static void release(int pos) { handle_release((uint8_t)(pos / NUM_COLS), (uint8_t)(pos % NUM_COLS), false); }
static void lock(void) { fn_on = true; press(POS_G); release(POS_G); fn_on = false; assert(mousekey_locked()); }
static void unlock_esc(void) { press(POS_ESC); release(POS_ESC); assert(!mousekey_locked()); }

int main(void) {
    mousekey_host_set(true); /* a host (the no-host rules are tested at the end) */
    /* A letter held into the lock: its release still reaches the host */
    press(POS_K);
    assert(s_down[HID_KEY_K]);
    lock();
    release(POS_K);
    assert(!s_down[HID_KEY_K]);

    /* Dragging (Fn layer J = left button) while Esc unlocks: the button stays down until J is
     * released, then goes up; Esc never reaches the host */
    int events = s_key_events;
    press(POS_J);
    assert(s_buttons_sent == 0x01);
    unlock_esc();
    assert(s_buttons_sent == 0x01 && s_key_events == events);
    release(POS_J);
    assert(s_buttons_sent == 0x00);
    assert(!s_down[HID_KEY_J]); /* the release is the button's, not the letter J's */

    /* Movement held while unlocking stops on release */
    lock();
    press(POS_E);
    assert(mousekey_has_active());
    unlock_esc();
    assert(mousekey_has_active());
    release(POS_E);
    assert(!mousekey_has_active() && !s_down[HID_KEY_E]);

    /* A key dropped by the lock sends nothing, not even its release after unlocking */
    lock();
    events = s_key_events;
    press(POS_K);
    unlock_esc();
    release(POS_K);
    assert(s_key_events == events && !s_down[HID_KEY_K]);

    /* A modifier held across the lock works and is released; a letter pressed after unlocking
     * types normally */
    press(POS_CTRL);
    lock();
    assert(s_down[HID_KEY_CONTROL_LEFT]);
    press(POS_ESC); /* Ctrl held: Ctrl + Esc is a shortcut, sent; still locked */
    assert(s_down[HID_KEY_ESCAPE] && mousekey_locked());
    release(POS_ESC);
    fn_on = true; /* the lock key unlocks, modifier or not */
    press(POS_G);
    release(POS_G);
    fn_on = false;
    assert(!mousekey_locked() && s_down[HID_KEY_CONTROL_LEFT]);
    release(POS_CTRL);
    assert(!s_down[HID_KEY_CONTROL_LEFT]);
    press(POS_K);
    assert(s_down[HID_KEY_K]);
    release(POS_K);
    assert(!s_down[HID_KEY_K]);

    /* Space is the left button while locked, SpaceFn's hold-tap or a plain Space: at once, no tap
     * or layer; its release lifts the button even after unlocking; unlocked, it is Space again */
    const uint32_t spaces[2] = {HT(1, HID_KEY_SPACE), HID_KEY_SPACE};
    for (int i = 0; i < 2; i++) {
        base[POS_K] = spaces[i];
        lock();
        events = s_key_events;
        press(POS_K);
        assert(s_buttons_sent == 0x01);
        release(POS_K);
        assert(s_buttons_sent == 0x00);
        press(POS_K);
        unlock_esc();
        assert(s_buttons_sent == 0x01);
        release(POS_K);
        assert(s_buttons_sent == 0x00 && s_key_events == events && !s_down[HID_KEY_SPACE]);
    }
    base[POS_K] = HID_KEY_TAB; /* Tab passes while locked, also with Fn held */
    lock();
    press(POS_K);
    assert(s_down[HID_KEY_TAB]);
    release(POS_K);
    fn_on = true;
    press(POS_K);
    assert(s_down[HID_KEY_TAB]);
    release(POS_K);
    fn_on = false;
    assert(!s_down[HID_KEY_TAB]);
    unlock_esc();
    base[POS_K] = HID_KEY_SPACE;
    press(POS_K); /* unlocked: a plain Space types */
    assert(s_down[HID_KEY_SPACE]);
    release(POS_K);
    base[POS_K] = HID_KEY_K;

    /* Latch: Fn (an MO key, here at POS_CTRL) + a button keeps that button down after both are
     * released; K is the Fn layer's right button for these tests */
    base[POS_CTRL] = MO(1);
    fnl[POS_K] = K_MS_BTN2;
    lock();
    events = s_key_events;
    press(POS_CTRL);
    press(POS_J);
    assert(s_buttons_sent == 0x01 && mousekey_latched() == K_MS_BTN1);
    release(POS_J);
    release(POS_CTRL);
    assert(s_buttons_sent == 0x01);
    press(POS_E); /* movement still works, dragging */
    assert(mousekey_has_active() && s_buttons_sent == 0x01);
    release(POS_E);
    press(POS_K); /* other buttons are ignored, Fn or not */
    release(POS_K);
    press(POS_CTRL);
    press(POS_K);
    release(POS_K);
    release(POS_CTRL);
    assert(s_buttons_sent == 0x01);
    g_mock_ticks += 5000; /* past the lock's 500 ms orange */
    press(POS_J); /* the same button: lets go, still locked; blue twice, as Delete */
    assert(s_buttons_sent == 0x00 && !mousekey_latched() && mousekey_locked());
    bool let_go_blue;
    assert(mousekey_lock_led_blue(g_mock_ticks, &let_go_blue) && !let_go_blue); /* dark first */
    assert(mousekey_lock_led_blue(g_mock_ticks + 100, &let_go_blue) && let_go_blue);
    assert(!mousekey_lock_led_blue(g_mock_ticks + 400, &let_go_blue));
    g_mock_ticks += 400; /* on past the flashes just looked at */
    release(POS_J);
    assert(s_buttons_sent == 0x00);
    press(POS_J); /* Fn released: J clicks again */
    assert(s_buttons_sent == 0x01);
    release(POS_J);
    assert(s_buttons_sent == 0x00);

    /* Only the first button with Fn held; Esc lets go and unlocks */
    press(POS_CTRL);
    press(POS_K);
    press(POS_J);
    assert(s_buttons_sent == 0x02 && mousekey_latched() == K_MS_BTN2);
    release(POS_J);
    release(POS_K);
    release(POS_CTRL);
    assert(s_buttons_sent == 0x02);
    unlock_esc();
    assert(s_buttons_sent == 0x00 && !mousekey_latched());

    /* Fn + Space latches the left button; the lock key lets go and unlocks */
    base[POS_K] = HID_KEY_SPACE;
    fnl[POS_K] = K_NULL;
    lock();
    press(POS_CTRL);
    press(POS_K);
    release(POS_K);
    release(POS_CTRL);
    assert(s_buttons_sent == 0x01 && mousekey_latched() == K_MS_BTN1);
    fn_on = true;
    press(POS_G);
    release(POS_G);
    fn_on = false;
    assert(!mousekey_locked() && s_buttons_sent == 0x00);

    /* Fn still held from the lock key (its layer on): the next button latches; unlocking from
     * elsewhere (host asleep) lets go */
    fn_on = true;
    press(POS_G);
    release(POS_G);
    press(POS_J);
    release(POS_J);
    fn_on = false;
    assert(mousekey_locked() && s_buttons_sent == 0x01);
    mousekey_lock_set(false, g_mock_ticks);
    assert(s_buttons_sent == 0x00 && !mousekey_latched());

    /* Fn + the latched button: auto click only within 1 s of the latch; later it lets go (as J) */
    lock();
    g_mock_ticks += 5000; /* past the lock's sequence */
    press(POS_CTRL);
    press(POS_J); /* latch */
    release(POS_J);
    release(POS_CTRL);
    assert(mousekey_latched() == K_MS_BTN1 && s_buttons_sent == 0x01);
    g_mock_ticks += 1500; /* more than 1 s later */
    press(POS_CTRL);
    press(POS_J);
    release(POS_J);
    release(POS_CTRL);
    assert(!mousekey_autoclicking() && !mousekey_latched() && s_buttons_sent == 0x00 && mousekey_locked());
    bool win_blue; /* let go: blue twice */
    assert(mousekey_lock_led_blue(g_mock_ticks, &win_blue) && !win_blue); /* dark first */
    assert(mousekey_lock_led_blue(g_mock_ticks + 100, &win_blue) && win_blue);
    g_mock_ticks += 3000;
    press(POS_CTRL);
    press(POS_J); /* latch again */
    release(POS_J);
    g_mock_ticks += 999; /* within 1 s: auto click */
    press(POS_J);
    release(POS_J);
    release(POS_CTRL);
    assert(mousekey_autoclicking() == K_MS_BTN1 && !mousekey_latched());
    mousekey_lock_set(false, g_mock_ticks);
    assert(s_buttons_sent == 0x00);

    /* Auto click: latched, then Fn + that button again; other buttons ignored; digits are
     * ignored keys; the button again (no Fn) stops it; Esc while clicking stops and unlocks */
    lock();
    press(POS_CTRL);
    press(POS_J);
    release(POS_J);
    press(POS_J);
    release(POS_J);
    release(POS_CTRL);
    assert(mousekey_autoclicking() == K_MS_BTN1 && !mousekey_latched() && s_buttons_sent == 0x01);
    fnl[POS_K] = K_MS_BTN2;
    press(POS_K);
    release(POS_K);
    assert(s_buttons_sent == 0x01 && mousekey_autoclicking() == K_MS_BTN1);
    fnl[POS_K] = K_NULL;
    base[POS_K] = HID_KEY_0; /* digits pick no rate any more: ignored keys, the clicking goes on */
    press(POS_K);
    release(POS_K);
    assert(mousekey_autoclicking() == K_MS_BTN1);
    base[POS_K] = HID_KEY_5;
    press(POS_K);
    release(POS_K);
    assert(mousekey_autoclicking() == K_MS_BTN1);
    g_mock_ticks += 5000; /* past the lock's 1 s sequence */
    press(POS_J);
    assert(!mousekey_autoclicking() && s_buttons_sent == 0x00 && mousekey_locked());
    bool stop_blue; /* stopped by the button: blue twice, as Delete */
    assert(mousekey_lock_led_blue(g_mock_ticks, &stop_blue) && !stop_blue); /* dark first */
    assert(mousekey_lock_led_blue(g_mock_ticks + 100, &stop_blue) && stop_blue);
    assert(!mousekey_lock_led_blue(g_mock_ticks + 400, &stop_blue)); /* over */
    g_mock_ticks += 400; /* on past the flashes just looked at */
    release(POS_J);
    press(POS_CTRL);
    press(POS_J);
    press(POS_J);
    release(POS_J);
    release(POS_CTRL);
    assert(mousekey_autoclicking() == K_MS_BTN1);
    unlock_esc();
    assert(!mousekey_autoclicking() && s_buttons_sent == 0x00);
    base[POS_K] = HID_KEY_K;

    /* Delete (Backspace on the base layer) ends a latch or auto click, still locked; sends nothing */
    events = s_key_events;
    base[POS_K] = HID_KEY_BACKSPACE;
    lock();
    press(POS_CTRL);
    press(POS_J);
    release(POS_J);
    release(POS_CTRL);
    assert(mousekey_latched() && s_buttons_sent == 0x01);
    press(POS_K);
    release(POS_K);
    assert(!mousekey_latched() && s_buttons_sent == 0x00 && mousekey_locked());
    press(POS_CTRL);
    press(POS_J);
    press(POS_J);
    release(POS_J);
    release(POS_CTRL);
    assert(mousekey_autoclicking() == K_MS_BTN1);
    press(POS_K);
    release(POS_K);
    assert(!mousekey_autoclicking() && !mousekey_latched() && s_buttons_sent == 0x00 && mousekey_locked());
    press(POS_K); /* nothing to end: nothing happens */
    release(POS_K);
    assert(mousekey_locked() && s_key_events == events && !s_down[HID_KEY_BACKSPACE]);
    unlock_esc();
    base[POS_K] = HID_KEY_K;

    /* Fn held while Esc unlocks and released after: the next lock starts with Fn up */
    lock();
    press(POS_CTRL);
    unlock_esc();
    release(POS_CTRL);
    lock();
    press(POS_J);
    assert(s_buttons_sent == 0x01 && !mousekey_latched());
    release(POS_J);
    unlock_esc();
    assert(s_key_events == events && s_buttons_sent == 0x00);
    base[POS_CTRL] = HID_KEY_CONTROL_LEFT;
    base[POS_K] = HID_KEY_K;

    /* Jiggle key (K here, on the Fn layer): Fn + K turns it on (never off) unlocked; while locked K
     * alone too. Any other key press ends it after doing its own job; Fn (MO) does not */
    fnl[POS_K] = K_MOUSE_JIGGLE;
    base[POS_CTRL] = MO(1);
    fn_on = true;
    press(POS_K);
    release(POS_K);
    fn_on = false;
    assert(mousekey_jiggling());
    press(POS_CTRL); /* Fn: still on; Fn + K: still on */
    fn_on = true;
    assert(mousekey_jiggling());
    press(POS_K);
    release(POS_K);
    fn_on = false;
    release(POS_CTRL);
    assert(mousekey_jiggling());
    press(POS_E); /* a letter: typed, and jiggle ends */
    assert(s_down[HID_KEY_E] && !mousekey_jiggling());
    release(POS_E);
    fn_on = true;
    press(POS_K);
    release(POS_K);
    fn_on = false;
    assert(mousekey_jiggling());
    lock(); /* the lock key is a key press too: locked, jiggle off */
    assert(!mousekey_jiggling());
    events = s_key_events;
    press(POS_K); /* locked: K alone turns it on */
    release(POS_K);
    assert(mousekey_jiggling() && mousekey_locked());
    press(POS_K); /* and again: still on */
    release(POS_K);
    assert(mousekey_jiggling() && mousekey_locked());
    press(POS_J); /* a mouse button: clicks, and jiggle ends */
    assert(s_buttons_sent == 0x01 && !mousekey_jiggling());
    release(POS_J);
    press(POS_K);
    release(POS_K);
    assert(mousekey_jiggling() && mousekey_locked());
    press(POS_E); /* any other key while locked, even one the lock ignores (E): jiggle ends */
    release(POS_E);
    assert(!mousekey_jiggling() && mousekey_locked());
    unlock_esc();
    assert(s_key_events == events);
    fnl[POS_K] = K_NULL;
    base[POS_CTRL] = HID_KEY_CONTROL_LEFT;

    for (int i = 0; i < 256; i++) assert(!s_down[i]);
    assert(s_buttons_sent == 0 && !mousekey_has_active());
    puts("keyboard mouse lock: held keys, drags and movement end with their key's release; Space clicks; Fn + button latches, again: auto click");

    TickType_t T = g_mock_ticks + 100000; /* each part from its own base, so time only moves forward */
    g_mock_ticks = T;
    /* Key turbo: Fn + K = the turbo key; a digit can repeat; Fn + a digit is no rate key any more */
    base[POS_J] = HID_KEY_5;
    fnl[POS_K] = K_KEY_TURBO;
    fnl[POS_J] = K_NULL; /* Fn + 5: as the base 5 (F5 would be there on an HHKB) */
    turbo_reset();
    memset(s_down, 0, sizeof(s_down));
    events = s_key_events;
    fn_on = true;
    press(POS_K); /* armed */
    release(POS_K);
    assert(turbo_armed() && s_key_events == events);
    fn_on = false;
    press(POS_J); /* 5 (Fn released): the key that repeats, not typed by this press */
    release(POS_J);
    assert(!turbo_armed() && turbo_target() == HID_KEY_5 && s_key_events == events);
    turbo_check_timeouts(at(T + 0));
    assert(s_down[HID_KEY_5]); /* the turbo's press */
    turbo_check_timeouts(at(T + 18)); /* 28 per second at start-up: 18 ms down */
    assert(!s_down[HID_KEY_5]);
    fn_on = true; /* repeating: Fn + 5 (F5 here) types as usual, the turbo goes on */
    fnl[POS_J] = HID_KEY_F5;
    press(POS_J);
    assert(s_down[HID_KEY_F5]);
    release(POS_J);
    fnl[POS_J] = K_NULL;
    fn_on = false;
    assert(!s_down[HID_KEY_F5] && !turbo_armed() && turbo_target() == HID_KEY_5);
    press(POS_E); /* other keys type as usual */
    assert(s_down[HID_KEY_E] && turbo_target() == HID_KEY_5);
    release(POS_E);
    press(POS_J); /* the repeating key pressed: its own until released */
    assert(s_down[HID_KEY_5]);
    turbo_check_timeouts(at(T + 36)); /* held: the turbo leaves it down */
    assert(s_down[HID_KEY_5]);
    g_mock_ticks = T + 300; /* released at 300: the turbo starts over from there */
    release(POS_J);
    assert(!s_down[HID_KEY_5]);
    assert(turbo_check_timeouts(at(T + 300)) == 18 && s_down[HID_KEY_5]); /* the turbo again */
    T += 100000;
    g_mock_ticks = T;
    events = s_key_events;
    fn_on = true; /* the turbo key while repeating: 5 stops, choosing again; E is chosen */
    press(POS_K);
    release(POS_K);
    fn_on = false;
    assert(turbo_armed() && !turbo_target() && !s_down[HID_KEY_5]);
    press(POS_E);
    release(POS_E);
    assert(turbo_target() == HID_KEY_E && !s_down[HID_KEY_5]);
    events = s_key_events;
    press(POS_ESC); /* Esc: stops it, not sent */
    release(POS_ESC);
    assert(!turbo_has_active() && !s_down[HID_KEY_ESCAPE] && !s_down[HID_KEY_E]);
    press(POS_ESC); /* Esc alone again: typed */
    assert(s_down[HID_KEY_ESCAPE]);
    release(POS_ESC);
    fn_on = true; /* armed, then a key that can't repeat (Ctrl passes through, armed still) */
    press(POS_K);
    release(POS_K);
    fn_on = false;
    base[POS_CTRL] = HID_KEY_CONTROL_LEFT;
    press(POS_CTRL);
    release(POS_CTRL);
    assert(turbo_armed() && !turbo_target());
    press(POS_E);
    release(POS_E);
    assert(turbo_target() == HID_KEY_E);
    lock(); /* the mouse lock stops it */
    assert(!turbo_has_active());
    fn_on = true; /* the turbo key does nothing while locked */
    press(POS_K);
    release(POS_K);
    fn_on = false;
    assert(!turbo_has_active());
    unlock_esc();
    puts("keyboard key turbo: a digit can repeat, Fn + digit types as usual, other keys type, Esc stops, lock stops it");

    /* Lock flow: K = Cmd, Ctrl = Fn (MO 1), E = letter E / Fn layer cursor up, J = Enter */
    base[POS_K] = HID_KEY_GUI_LEFT;
    base[POS_CTRL] = MO(1);
    base[POS_J] = HID_KEY_ENTER;
    fnl[POS_J] = K_NULL;
    fnl[POS_K] = K_NULL;
    memset(s_down, 0, sizeof(s_down));
    lock();
    /* D: Enter passes */
    press(POS_J);
    assert(s_down[HID_KEY_ENTER]);
    release(POS_J);
    assert(!s_down[HID_KEY_ENTER]);
    /* A: a key the lock ignores: not sent, orange at once while held, dark at the release (claude.108) */
    base[POS_J] = HID_KEY_Q;
    events = s_key_events;
    g_mock_ticks = T + 5000; /* past the lock's 500 ms orange */
    bool on;
    assert(mousekey_lock_led(T + 5000, &on) && !on);
    press(POS_J);
    assert(mousekey_lock_led(T + 5000, &on) && on);
    release(POS_J);
    assert(s_key_events == events && mousekey_lock_led(T + 5000, &on) && !on);
    /* held: lit until its release (after 400 ms), then dark */
    g_mock_ticks = T + 20000;
    press(POS_J);
    assert(mousekey_lock_led(T + 21500, &on) && on);
    g_mock_ticks = T + 21500;
    release(POS_J);
    assert(s_key_events == events && mousekey_lock_led(T + 21500, &on) && !on);
    /* C: Fn held = fast; released: normal */
    press(POS_CTRL);
    assert(mousekey_fast_on());
    release(POS_CTRL);
    assert(!mousekey_fast_on());
    /* B: Cmd held: keys as outside the lock; E = the letter, Fn + E = cursor up, Esc = Esc (still locked) */
    press(POS_K);
    assert(s_down[HID_KEY_GUI_LEFT]);
    press(POS_E);
    assert(s_down[HID_KEY_E]);
    release(POS_E);
    assert(!s_down[HID_KEY_E]);
    press(POS_CTRL); /* Fn: still the lock's (fast too) */
    assert(mousekey_fast_on());
    events = s_key_events;
    press(POS_E); /* Cmd + Fn + E: the Fn layer's cursor up, no letter */
    assert(!s_down[HID_KEY_E] && s_key_events == events && mousekey_has_active());
    release(POS_E);
    release(POS_CTRL);
    press(POS_ESC); /* Cmd + Esc: sent, still locked */
    assert(s_down[HID_KEY_ESCAPE] && mousekey_locked());
    release(POS_ESC);
    assert(!s_down[HID_KEY_ESCAPE]);
    press(POS_CTRL); /* Cmd + Fn + G: the lock key, unlocks */
    press(POS_G);
    assert(!mousekey_locked());
    release(POS_G);
    release(POS_CTRL);
    release(POS_K);
    assert(!s_down[HID_KEY_GUI_LEFT] && !s_down[HID_KEY_G]);
    lock();
    /* Shift doesn't count: Shift + E stays the lock's cursor up */
    base[POS_K] = HID_KEY_SHIFT_LEFT;
    press(POS_K);
    events = s_key_events;
    press(POS_E);
    assert(!s_down[HID_KEY_E] && s_key_events == events);
    release(POS_E);
    release(POS_K);
    unlock_esc();
    T += 100000;
    g_mock_ticks = T;
    puts("keyboard lock flow: Enter passes, ignored keys remind, Fn = fast, Cmd/Ctrl/Option = shortcuts as outside, Shift doesn't");

    /* Turbo on SpaceFn (a hold-tap): Space repeats; Cmd held pauses it (the key up, no presses) */
    base[POS_J] = HT(1, HID_KEY_SPACE);
    base[POS_K] = HID_KEY_GUI_LEFT;
    fnl[POS_E] = K_KEY_TURBO;
    turbo_reset();
    memset(s_down, 0, sizeof(s_down));
    fn_on = true;
    press(POS_E); /* Fn + E: the turbo key here */
    release(POS_E);
    fn_on = false;
    press(POS_J); /* SpaceFn: Space is the key, chosen at once */
    release(POS_J);
    assert(turbo_target() == HID_KEY_SPACE);
    turbo_check_timeouts(at(T + 0));
    assert(s_down[HID_KEY_SPACE]);
    press(POS_K); /* Cmd */
    shortcut_pause(at(T + 5)); /* as keyboard_check does after the event */
    assert(!s_down[HID_KEY_SPACE] && turbo_check_timeouts(at(T + 10)) == portMAX_DELAY);
    release(POS_K);
    shortcut_pause(at(T + 300));
    assert(turbo_check_timeouts(at(T + 300)) == 18 && s_down[HID_KEY_SPACE]);
    press(POS_K); /* Cmd + Esc while repeating: Esc sent (Cmd + Option + Esc), still repeating */
    shortcut_pause(at(T + 400));
    press(POS_ESC);
    assert(s_down[HID_KEY_ESCAPE] && turbo_target() == HID_KEY_SPACE);
    release(POS_ESC);
    fn_on = true; /* armed (Space stops), then Cmd + E: the shortcut is sent, E isn't chosen, still armed */
    press(POS_E);
    release(POS_E);
    fn_on = false;
    assert(turbo_armed());
    base[POS_J] = HID_KEY_C;
    press(POS_J);
    assert(s_down[HID_KEY_C] && turbo_armed() && !turbo_target() && !s_down[HID_KEY_SPACE]);
    release(POS_J);
    release(POS_K);
    shortcut_pause(at(T + 500));
    press(POS_J); /* Cmd up: C is chosen */
    release(POS_J);
    assert(turbo_target() == HID_KEY_C && !turbo_armed());
    fn_on = true; /* armed (C stops), Fn + J = jiggle here: nothing with the turbo, still armed */
    fnl[POS_J] = K_MOUSE_JIGGLE;
    press(POS_E);
    release(POS_E);
    press(POS_J);
    release(POS_J);
    fn_on = false;
    bool jb, jo;
    assert(!mousekey_jiggling() && turbo_armed() && !turbo_target());
    assert(!mousekey_jiggle_led(at(T + 600), false, &jb, &jo)); /* nor its pattern */
    press(POS_ESC);
    release(POS_ESC);
    assert(!turbo_has_active());
    fn_on = true; /* jiggle on, then the turbo key: jiggle off silently (no blue x2 left for later) */
    press(POS_J);
    release(POS_J);
    assert(mousekey_jiggling());
    press(POS_E);
    release(POS_E);
    fn_on = false;
    assert(!mousekey_jiggling() && turbo_armed());
    assert(!mousekey_jiggle_led(at(T + 5000), false, &jb, &jo));
    fnl[POS_J] = K_NULL;
    press(POS_ESC);
    release(POS_ESC);
    assert(!turbo_has_active() && !s_down[HID_KEY_SPACE] && !s_down[HID_KEY_C]);
    fn_on = true; /* armed (nothing repeating), then Fn + G (the lock key): the lock starts, the turbo stops */
    press(POS_E);
    release(POS_E);
    assert(turbo_armed());
    press(POS_G);
    release(POS_G);
    fn_on = false;
    assert(mousekey_locked() && !turbo_has_active());
    unlock_esc();
    fnl[POS_E] = K_MS_UP;
    puts("keyboard turbo: SpaceFn repeats Space, Cmd held pauses it, Cmd + Esc and shortcuts while armed pass; keys that can't repeat work while armed, no jiggle with the turbo");

    /* Globe (Fn + K here): consumer 0x29D held as long as the key, so a key pressed meanwhile is
     * Globe + that key; still Globe when Fn is released first (the press decides); dropped in the lock */
    fnl[POS_K] = K_GLOBE;
    fn_on = true;
    press(POS_K);
    assert(s_consumer == 0x29D);
    fn_on = false;
    press(POS_E);
    assert(s_down[HID_KEY_E] && s_consumer == 0x29D);
    release(POS_E);
    release(POS_K);
    assert(s_consumer == 0 && !s_down[HID_KEY_K]);
    /* Globe held: a key whose Fn-layer key is an arrow sends the arrow without Fn (POS_J here), other
     * keys their own (E above); the arrow's release matches its press even after Globe is let go */
    fnl[POS_J] = K_LEFT;
    fn_on = true;
    press(POS_K);
    fn_on = false;
    press(POS_J);
    assert(s_down[HID_KEY_ARROW_LEFT] && !s_down[base[POS_J]] && s_consumer == 0x29D);
    release(POS_K);
    release(POS_J);
    assert(!s_down[HID_KEY_ARROW_LEFT] && s_consumer == 0);
    press(POS_J); /* Globe up: its own key again */
    assert(s_down[base[POS_J]] && !s_down[HID_KEY_ARROW_LEFT]);
    release(POS_J);
    /* In the lock Globe works, and held the lock steps aside as for Cmd (owner, 2026-12-05): E is E,
     * the Fn layer's arrow is the arrow without Fn, Esc is Esc; still locked; let go, locked again */
    lock();
    fn_on = true;
    press(POS_K);
    fn_on = false;
    assert(s_consumer == 0x29D && mousekey_locked());
    press(POS_E);
    assert(s_down[HID_KEY_E]);
    release(POS_E);
    press(POS_J);
    assert(s_down[HID_KEY_ARROW_LEFT] && !s_down[base[POS_J]]);
    release(POS_J);
    press(POS_ESC);
    assert(s_down[HID_KEY_ESCAPE] && mousekey_locked());
    release(POS_ESC);
    release(POS_K);
    assert(s_consumer == 0 && mousekey_locked());
    events = s_key_events;
    press(POS_E); /* Globe up: the lock's again, E ignored */
    release(POS_E);
    assert(s_key_events == events && !s_down[HID_KEY_E]);
    fnl[POS_J] = K_MS_BTN1;
    unlock_esc();
    fnl[POS_K] = K_NULL;
    puts("keyboard globe: held as long as the key, Fn released first keeps it, the Fn layer's arrows without Fn while held; in the lock it works and steps the lock aside");

    /* Lock on / off (owner, 2026-12-15): on on the Fn layer's G, off on K. Each gives its state
     * whatever the state before: off unlocked shows the unlock's blue and sends nothing; on locked (Fn + G, or
     * G alone, as the lock reads the Fn layer) shows the speed once and stays locked; off
     * locked (Fn + K, or K alone) unlocks. No press or release of either reaches the host */
    assert(!mousekey_locked());
    fnl[POS_G] = K_MOUSE_LOCK_ON;
    fnl[POS_K] = K_MOUSE_LOCK_OFF;
    uint32_t base_k = base[POS_K]; /* Cmd here, from the Globe tests: a letter for these */
    base[POS_K] = HID_KEY_K;
    events = s_key_events;
    fn_on = true;
    s_lock_shown = false;
    press(POS_K); /* off, unlocked: still unlocked, the unlock's blue 500 ms all the same */
    release(POS_K);
    assert(!mousekey_locked() && s_key_events == events);
    {
        mousekey_lock_leds_t l;
        TickType_t t0 = g_mock_ticks;
        assert(mousekey_lock_leds(t0, &l) && l.blue_shown && l.blue && !l.orange);
        assert(!mousekey_lock_leds(at(t0 + pdMS_TO_TICKS(LOCK_SEQ_MS)), &l)); /* over: nothing shown */
    }
    press(POS_G); /* on: locks */
    release(POS_G);
    assert(mousekey_locked() && s_warn_held == 0);
    s_shot.n = 0;
    press(POS_G); /* on again: still locked, the speed once (one flash: standard), no warning */
    assert(mousekey_locked() && s_warn_held == 0 && s_shot.n == 1 && s_shot.at == g_mock_ticks);
    release(POS_G);
    assert(mousekey_locked() && s_warn_held == 0);
    fn_on = false;
    mousekey_slow_toggle(g_mock_ticks); /* slow */
    s_shot.n = 0;
    press(POS_G); /* G alone in the lock: the same, two flashes while slow; no unlock */
    assert(mousekey_locked() && s_warn_held == 0 && s_shot.n == 2);
    release(POS_G);
    assert(mousekey_locked() && mousekey_slow());
    mousekey_slow_toggle(g_mock_ticks); /* standard again */
    s_shot.n = 0;
    press(POS_K); /* K alone in the lock: off, unlocks */
    release(POS_K);
    assert(!mousekey_locked());
    fn_on = true;
    press(POS_G);
    release(POS_G);
    press(POS_K); /* Fn + K: unlocks too */
    release(POS_K);
    fn_on = false;
    assert(!mousekey_locked() && s_key_events == events && !s_down[HID_KEY_G] && !s_down[HID_KEY_K]);
    /* From a tap dance or combo (no key position): the same states; on locked shows the speed */
    s_lock_shown = false;
    assert(fork_system_key(K_MOUSE_LOCK_OFF, true) && !mousekey_locked() && s_lock_shown);
    assert(fork_system_key(K_MOUSE_LOCK_ON, true) && mousekey_locked());
    s_shot.n = 0;
    assert(fork_system_key(K_MOUSE_LOCK_ON, true) && mousekey_locked() && s_warn_held == 0 && s_shot.n == 1);
    assert(fork_system_key(K_MOUSE_LOCK_ON, false) && mousekey_locked());
    assert(fork_system_key(K_MOUSE_LOCK_OFF, true) && !mousekey_locked());
    /* No host: on and off do nothing, show nothing (as the toggle) */
    mousekey_host_set(false);
    s_lock_shown = false;
    fn_on = true;
    press(POS_G);
    release(POS_G);
    press(POS_K);
    release(POS_K);
    fn_on = false;
    assert(!mousekey_locked() && !s_lock_shown && s_key_events == events);
    mousekey_host_set(true);
    fnl[POS_G] = K_MOUSE_LOCK;
    base[POS_K] = base_k;
    puts("keyboard lock on / off: on locks (locked: the speed once, G alone too), off unlocks (unlocked: the unlock blue), nothing sent");

    /* No host takes reports (owner, 2026-12-09): the lock, jiggle, key turbo and Globe keys do
     * nothing, show nothing and send nothing, nor at their release; a host again: they work */
    TickType_t T2 = g_mock_ticks + 10000U;
    g_mock_ticks = T2;
    mousekey_jiggle_off();
    turbo_reset();
    mousekey_host_set(false);
    assert(!mousekey_host_awake());
    bool b, o;
    mousekey_lock_leds_t ll;
    events = s_key_events;
    fn_on = true;
    press(POS_G); /* the lock key */
    release(POS_G);
    assert(!mousekey_locked() && !mousekey_lock_leds(at(T2 + 1), &ll));
    fnl[POS_K] = K_MOUSE_JIGGLE;
    press(POS_K);
    release(POS_K);
    assert(!mousekey_jiggling() && !mousekey_jiggle_led(at(T2 + 2), false, &b, &o));
    fnl[POS_K] = K_KEY_TURBO;
    press(POS_K);
    release(POS_K);
    assert(!turbo_has_active() && !turbo_led(at(T2 + 3), &b, &o));
    fnl[POS_K] = K_GLOBE;
    press(POS_K);
    assert(!keyboard_globe_held() && s_consumer == 0);
    fn_on = false;
    fnl[POS_J] = K_LEFT;
    press(POS_J); /* Globe never held: J is J, not the Fn layer's arrow */
    assert(s_down[base[POS_J]] && !s_down[HID_KEY_ARROW_LEFT]);
    release(POS_J);
    release(POS_K);
    assert(s_consumer == 0 && s_key_events == events + 2); /* only J's press and release */
    /* The host goes (owner, 2026-12-09): the lock (latch, auto click) and jiggle end silently, and
     * blue flashes twice once (not the unlock's 500 ms blue, nor jiggle's own stop) */
    mousekey_host_set(true);
    fnl[POS_K] = K_MOUSE_JIGGLE;
    fn_on = true;
    press(POS_K); /* Fn + K: jiggle on */
    release(POS_K);
    fn_on = false;
    assert(mousekey_jiggling());
    s_jiggle_blink.n = 0; /* its turn-on pattern over */
    fnl[POS_J] = K_MS_BTN1;
    lock();
    s_lock_shown = false; /* the lock's sequence over */
    s_jiggle_blink.n = 0;
    press(POS_J); /* left button held */
    assert(s_buttons_sent == 0x01);
    mousekey_slow_toggle(g_mock_ticks); /* slow (Fn+A) */
    s_shot.n = 0;
    assert(mousekey_slow());
    TickType_t T3 = at(T2 + 1000);
    mousekey_host_set(false);
    mousekey_host_lost(T3);
    assert(!mousekey_locked() && !mousekey_jiggling() && !mousekey_slow()); /* speed standard again */
    assert(!mousekey_lock_leds(at(T3 + 1), &ll)); /* no unlock sequence, no slow toggle flashes */
    int lit = 0, prev = 0;
    for (TickType_t t = T3 + 1; t < T3 + 600; t++) { /* two blue flashes at once, then dark */
        int now_lit = mousekey_jiggle_led(at(t), true, &b, &o) && b && !o;
        if (now_lit && !prev) lit++;
        prev = now_lit;
    }
    assert(lit == 2 && !mousekey_jiggle_led(at(T3 + 700), false, &b, &o));
    release(POS_J); /* the button's release still goes out */
    assert(s_buttons_sent == 0x00);
    /* A host switch (Fn+Ctrl: slot, pairing, USB): the lock ends silently, and the loss it causes
     * within 5 s shows nothing; a later loss shows again */
    mousekey_host_set(true);
    fn_on = true;
    press(POS_G);
    release(POS_G);
    fn_on = false;
    assert(mousekey_locked());
    s_lock_shown = false;
    s_jiggle_blink.n = 0;
    mousekey_slow_toggle(g_mock_ticks);
    s_shot.n = 0;
    TickType_t T4 = at(T3 + 2000);
    mousekey_host_switch(T4);
    assert(!mousekey_slow());
    assert(!mousekey_locked() && !mousekey_lock_leds(at(T4 + 1), &ll) && !mousekey_jiggle_led(at(T4 + 1), true, &b, &o));
    mousekey_host_set(false);
    mousekey_host_lost(at(T4 + 3000)); /* the old host's disconnect, 3 s later */
    for (TickType_t t = T4 + 3000; t < T4 + 3600; t++) assert(!mousekey_jiggle_led(at(t), true, &b, &o));
    mousekey_host_set(true);
    mousekey_host_set(false);
    mousekey_host_lost(at(T4 + 9000)); /* a later loss: blue twice again */
    assert(mousekey_jiggle_led(at(T4 + 9150), true, &b, &o) && b);
    fn_on = true;
    /* A host again: the lock key locks */
    mousekey_host_set(true);
    press(POS_G);
    release(POS_G);
    fn_on = false;
    assert(mousekey_locked());
    unlock_esc();
    fnl[POS_J] = K_MS_BTN1;
    fnl[POS_K] = K_NULL;
    puts("keyboard no host: the lock, jiggle, key turbo and Globe keys do nothing and show nothing; the host going ends the lock and jiggle and slow speed, blue twice once, not after a host switch");

    /* Hold repeat (owner, 2026-12-25): the eight keys, after 250 ms, 18 ms down / 18 ms up */
    base[POS_CTRL] = HID_KEY_CONTROL_LEFT;
    base[POS_J] = HID_KEY_J;
    base[POS_E] = HID_KEY_SHIFT_LEFT;
    fnl[POS_E] = fnl[POS_J] = K_NULL;
    turbo_reset();
    assert(!mousekey_slow());
    const uint8_t rep[] = {HID_KEY_BACKSPACE, HID_KEY_DELETE, HID_KEY_PAGE_UP, HID_KEY_PAGE_DOWN, HID_KEY_ARROW_RIGHT,
                           HID_KEY_ARROW_LEFT, HID_KEY_ARROW_DOWN, HID_KEY_ARROW_UP};
    for (unsigned k = 0; k < 256; k++) { /* exactly these keys */
        bool in = false;
        for (unsigned i = 0; i < sizeof(rep); i++) in |= rep[i] == k;
        assert(hold_repeat_ok(k) == in);
    }
#define HR_RUN(from, to) for (TickType_t t = (from); t < (to); t++) fork_check_timeouts(at(t), portMAX_DELAY)
    TickType_t H = g_mock_ticks + 1000U;
    for (unsigned i = 0; i < sizeof(rep); i++, H += 5000U) {
        base[POS_K] = rep[i];
        at(H);
        events = s_key_events;
        press(POS_K);
        assert(fork_check_timeouts(H, portMAX_DELAY) == 250U);
        HR_RUN(H, H + 268);
        assert(s_down[rep[i]] && s_key_events == events + 1); /* one press so far */
        HR_RUN(H + 268, H + 286);
        assert(!s_down[rep[i]] && s_key_events == events + 2);
        HR_RUN(H + 286, H + 304);
        assert(s_down[rep[i]] && s_key_events == events + 3);
        HR_RUN(H + 304, H + 250 + 360); /* ten periods in all: 1 + 9 presses, 10 releases */
        assert(s_key_events == events + 20);
        release(POS_K); /* let go: up, and nothing more */
        assert(!s_down[rep[i]]);
        events = s_key_events;
        HR_RUN(H + 610, H + 1500);
        assert(s_key_events == events && !s_down[rep[i]]);
    }
    base[POS_K] = HID_KEY_BACKSPACE;
    /* A tap: its press and release only */
    at(H);
    events = s_key_events;
    press(POS_K);
    HR_RUN(H, H + 249);
    release(POS_K);
    HR_RUN(H + 249, H + 900);
    assert(s_key_events == events + 2);
    H += 2000;
    /* Shift pressed and released meanwhile, and Fn: it goes on */
    at(H);
    press(POS_K);
    HR_RUN(H, H + 270); /* up */
    assert(!s_down[HID_KEY_BACKSPACE]);
    press(POS_E);
    HR_RUN(H + 270, H + 290);
    assert(s_hr_key && s_down[HID_KEY_BACKSPACE] && s_down[HID_KEY_SHIFT_LEFT]);
    release(POS_E);
    base[POS_E] = MO(1);
    press(POS_E);
    release(POS_E);
    assert(s_hr_key);
    /* Ctrl pressed while it is up: over, and no Ctrl + Backspace is sent */
    HR_RUN(H + 290, H + 306);
    assert(!s_down[HID_KEY_BACKSPACE]);
    press(POS_CTRL);
    events = s_key_events;
    HR_RUN(H + 306, H + 1500);
    assert(!s_down[HID_KEY_BACKSPACE] && s_key_events == events);
    release(POS_K);
    /* Ctrl held first: left to the host */
    press(POS_K);
    events = s_key_events;
    HR_RUN(H + 1500, H + 2500);
    assert(s_down[HID_KEY_BACKSPACE] && s_key_events == events);
    release(POS_K);
    release(POS_CTRL);
    H += 3000;
    /* Another key pressed while it is up: back down (still held), and over; a letter never repeats */
    at(H);
    press(POS_K);
    HR_RUN(H, H + 270);
    assert(!s_down[HID_KEY_BACKSPACE]);
    press(POS_J);
    assert(s_down[HID_KEY_BACKSPACE] && s_down[HID_KEY_J]);
    events = s_key_events;
    HR_RUN(H + 270, H + 1500);
    assert(s_key_events == events);
    release(POS_J);
    release(POS_K);
    assert(!s_down[HID_KEY_BACKSPACE] && !s_down[HID_KEY_J]);
    H += 2000;
    /* The host goes: over */
    at(H);
    press(POS_K);
    HR_RUN(H, H + 270);
    mousekey_host_set(false);
    events = s_key_events;
    HR_RUN(H + 270, H + 1500);
    assert(s_key_events == events);
    release(POS_K);
    mousekey_host_set(true);
    H += 2000;
    /* Slow (Fn+A) is the off switch: each of the keys is one press and one release, however long */
    fnl[POS_J] = K_MS_ACCEL0;
    base[POS_E] = MO(1);
    at(H);
    base[POS_K] = HID_KEY_ARROW_DOWN;
    press(POS_K); /* pressed at the standard speed: Fn+A ends it with the key back down */
    HR_RUN(H, H + 270);
    assert(!s_down[HID_KEY_ARROW_DOWN]);
    press(POS_E); /* Fn (the layer itself is fn_on in these tests) */
    fn_on = true;
    press(POS_J);
    release(POS_J);
    fn_on = false;
    release(POS_E);
    assert(mousekey_slow() && s_down[HID_KEY_ARROW_DOWN]);
    events = s_key_events;
    HR_RUN(H + 270, H + 1500);
    assert(s_key_events == events && s_down[HID_KEY_ARROW_DOWN]);
    release(POS_K);
    assert(!s_down[HID_KEY_ARROW_DOWN]);
    H += 2000;
    for (unsigned i = 0; i < sizeof(rep); i++, H += 2000U) {
        base[POS_K] = rep[i];
        at(H);
        events = s_key_events;
        press(POS_K);
        HR_RUN(H, H + 1500);
        assert(s_down[rep[i]] && s_key_events == events + 1);
        release(POS_K);
        assert(!s_down[rep[i]] && s_key_events == events + 2);
    }
    at(H); /* pressed while slow, Fn+A meanwhile: not until it is pressed again */
    press(POS_K);
    press(POS_E); /* Fn (the layer itself is fn_on in these tests) */
    fn_on = true;
    press(POS_J);
    release(POS_J);
    fn_on = false;
    release(POS_E);
    assert(!mousekey_slow());
    events = s_key_events;
    HR_RUN(H, H + 1000);
    assert(s_key_events == events);
    release(POS_K);
    H += 2000;
    at(H);
    events = s_key_events;
    press(POS_K);
    HR_RUN(H, H + 286);
    assert(s_key_events == events + 2);
    release(POS_K);
    /* SpaceFn's quick tap: Space repeats as they do; let go it is up; Ctrl held or slow: the host's */
    H += 2000;
    s_quick_tap = true;
    base[POS_K] = HT(1, HID_KEY_SPACE);
    at(H);
    events = s_key_events;
    press(POS_K);
    HR_RUN(H, H + 268);
    assert(s_down[HID_KEY_SPACE] && s_key_events == events + 1);
    HR_RUN(H + 268, H + 250 + 360);
    assert(s_key_events == events + 20);
    release(POS_K);
    assert(!s_down[HID_KEY_SPACE] && !s_hr_key);
    events = s_key_events;
    HR_RUN(H + 610, H + 1500);
    assert(s_key_events == events);
    H += 2000;
    at(H);
    press(POS_K); /* another key: back down, and over */
    HR_RUN(H, H + 270);
    assert(!s_down[HID_KEY_SPACE]);
    base[POS_J] = HID_KEY_J;
    press(POS_J);
    assert(s_down[HID_KEY_SPACE] && s_down[HID_KEY_J] && !s_hr_key);
    release(POS_J);
    release(POS_K);
    assert(!s_down[HID_KEY_SPACE]);
    press(POS_CTRL);
    press(POS_K);
    assert(!s_hr_key && s_down[HID_KEY_SPACE]);
    release(POS_K);
    release(POS_CTRL);
    mousekey_slow_toggle(H + 300);
    press(POS_K);
    assert(!s_hr_key && s_down[HID_KEY_SPACE]);
    release(POS_K);
    mousekey_slow_toggle(H + 300);
    base[POS_K] = HT(1, HID_KEY_J); /* only Space */
    press(POS_K);
    assert(!s_hr_key && s_down[HID_KEY_J]);
    release(POS_K);
    s_quick_tap = false;
    base[POS_K] = HID_KEY_SPACE; /* a plain Space key: left alone */
    press(POS_K);
    assert(!s_hr_key && s_down[HID_KEY_SPACE]);
    release(POS_K);
    puts("keyboard hold repeat: SpaceFn tapped then held repeats Space; a plain Space and other hold-taps don't");
    puts("keyboard hold repeat: arrows, Page Up / Down, Backspace and Delete after 250 ms; Shift and Fn keep it, other keys, Ctrl and no host end it; off while slow (Fn+A)");
    return 0;
}
