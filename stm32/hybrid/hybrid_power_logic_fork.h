/* Mouse fork: hybrid_power_logic.h's additions (included at its end; defined in
 * hybrid_power_logic_fork.inc). pwr_auto_t.unlinked: on batteries (never with usb_power) without a
 * Bluetooth connection (advertising, pairing or neither) and no Bluetooth update running;
 * unlinked_ms counts from pwr_unlinked_since. */
#ifndef HYBRID_POWER_LOGIC_FORK_H
#define HYBRID_POWER_LOGIC_FORK_H

/* ---- The power module's LEDs over the board's and Mouse Lock's ---- */
typedef struct {
    bool blue_busy, blue_on;     /* slot / USB blink */
    bool update, update_on;      /* firmware update running, its orange now */
    bool warn_busy, warn_on;     /* low-battery warning */
    bool orange_busy, orange_on; /* forget / update armed / host rejected */
} pwr_leds_t;
/* Lays the power module's LEDs over *blue / *orange: its blue blink turns a background orange
 * off; a firmware update, then the warning, then the orange blinks own orange; then one colour
 * (orange first). *was_busy: a blink ran at the last call. True once its blinks have ended (Mouse
 * Lock's periodic flash waits 2 s from then). */
bool pwr_leds_overlay(const pwr_leds_t *s, bool *was_busy, bool *blue, bool *orange);

/* ---- Off 4 h after the last key press (batteries only) ----
 * The rules above put the keyboard into deep sleep (any key wakes it); counted from the last key
 * press through that sleep, it turns off at PWR_FULL_OFF_MS like a switch hold: only the switch
 * held 1 s or USB power turns it on again. While jiggle, auto click or key turbo runs it counts
 * as a key press (hybrid_power.c), except at a low battery, where they stop instead. */
#define PWR_FULL_OFF_MS (4UL * 60UL * 60UL * 1000UL)
#define PWR_REPEATS_STOP_LEVEL 2U /* 5 % */
/* Off after 15 min unlinked (pwr_auto_t.unlinked), from deep sleep or while on (keys pressed
 * meanwhile reach no host); SW6 OFF only, like the rules above */
#define PWR_UNLINKED_OFF_MS (15UL * 60UL * 1000UL)

/* Where unlinked_ms counts from (since: its last value, key_at: the last key press): the link's
 * loss, which key presses don't move; while pairing the last key press, so each pairing (its chord
 * is one) gets its 10 min, then 5 more until off */
uint32_t pwr_unlinked_since(bool unlinked, bool pairing, uint32_t now, uint32_t since, uint32_t key_at);
/* A deep sleep entered now: how long until it turns off (0: at once), the sooner of 4 h after
 * the last key press and, while unlinked, 15 min after pwr_unlinked_since */
uint32_t pwr_full_off_left(const pwr_auto_t *a);
/* Awake: off now (orange 1 s), 15 min unlinked */
bool pwr_unlinked_off_due(const pwr_auto_t *a);
/* Jiggle, auto click and key turbo stop (and no longer keep the keyboard awake): on batteries at
 * PWR_REPEATS_STOP_LEVEL (5 %) or worse */
bool pwr_repeats_stop(uint8_t level, bool usb_power);

/* Start-up's blue: true = the Bluetooth slot number (batteries, also after USB is unplugged: the
 * keyboard restarts then; or Bluetooth selected), false = 1 s on (USB; batteries just inserted,
 * which only turns it off) */
bool pwr_boot_shows_slot(bool usb_power, bool cold, bool prefer_ble);

/* ---- Slot number on the LEDs (stepped every 100 ms) ----
 * Slots 1-4: blue blinks n times. Slots 5-8: one orange blink, then blue n - 4 times. *wait: steps
 * until blue starts (it stays busy, dark). */
void pwr_slot_blink_start(pwr_blink_t *blue, pwr_blink_t *orange, uint8_t *wait, uint8_t slot, uint8_t half_steps);
/* Blue's step; pwr_blink_step after the wait */
bool pwr_slot_blink_step(pwr_blink_t *blue, uint8_t *wait);

#endif /* HYBRID_POWER_LOGIC_FORK_H */
