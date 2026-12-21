/* Mouse fork: indicators_system.c's mouse lock, key turbo, jiggle and Globe LEDs, and the end of
 * the lock, turbo and jiggle when no host takes reports. Included once by indicators_system.c, so
 * upstream's file only carries the hook calls. */
#include "mousekey.h"
#include "turbo.h"

/* The next LED change of the lock's sequence or key turbo, if sooner than t */
static TickType_t fork_led_timeout(TickType_t now, TickType_t t) {
    mousekey_lock_leds_t l;
    mousekey_lock_leds(now, &l);
    TickType_t lock = l.left;
    TickType_t turbo = turbo_led_timeout(now);
    if (lock < t) t = lock;
    if (turbo < t) t = turbo;
    return t;
}

/* A host takes reports: USB mounted and awake, or Bluetooth selected and connected. The lock, jiggle
 * and key turbo never outlive it (fork_platform_tick); power-off and restarts clear them. */
static bool host_online(void) {
#ifdef HHKB_HYBRID
    if (hybrid_ble_transport_active()) return hybrid_ble_connected();
#endif
    return tud_mounted() && !tud_suspended();
}

static void fork_platform_tick(TickType_t now) {
    /* The keys check it: no host, no lock, jiggle, turbo or Globe (keyboard_fork.inc). Online to
     * offline: the lock (latch, auto click), jiggle and key turbo end silently, and blue flashes twice
     * once, unless a host switch caused it (owner, 2026-12-09). No host at start-up is no loss. */
    if (mousekey_host_set(host_online())) {
        turbo_stop(now, false);
        mousekey_host_lost(now);
    }
}

/* Over the LED modes: the lock's and key turbo's LEDs, Globe's blue. True while the lock holds
 * blue or key turbo shows (the jiggle's pattern waits then) */
static bool fork_leds(TickType_t now, bool lit[2], bool suspended) {
    /* mouse lock: LED 1 (the Hybrid's orange), whatever its mode; LED 0 (blue) in its sequence */
    mousekey_lock_leds_t lock;
    mousekey_lock_leds(now, &lock);
    if (lock.orange_shown) lit[1] = lock.orange && !suspended;
    bool lock_blue = lock.blue_shown;
    if (lock_blue) lit[0] = lock.blue && !suspended;
    bool turbo_blue, turbo_orange; /* key turbo (never with the lock): both LEDs */
    bool turbo_shown = turbo_led(now, &turbo_blue, &turbo_orange);
    if (turbo_shown) {
        lit[0] = turbo_blue && !suspended;
        lit[1] = turbo_orange && !suspended;
    }
    /* Globe held: blue on steadily (owner, 2026-12-04), over the LED modes, the lock and key turbo;
     * notify blinks, the power module's orange and the jiggle's pattern still go over it */
    if (keyboard_globe_held()) lit[0] = !suspended;
    return lock_blue || turbo_shown;
}

/* Jiggle: on / off at once; each jiggle's blue / orange / blue is dropped while orange is lit,
 * the lock holds blue or key turbo shows (one colour at a time on the Hybrid) */
static void fork_jiggle_leds(TickType_t now, bool lit[2], bool suspended, bool shown) {
    bool blue, orange;
    if (mousekey_jiggle_led(now, lit[1] || shown, &blue, &orange)) {
        lit[0] = blue && !suspended;
        lit[1] = orange && !suspended;
    }
}
