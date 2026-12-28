/* Mouse fork: hybrid_power.c's additions, included once by hybrid_power.c before enter_off (it
 * uses that file's state and pins) so upstream's file only carries the hook calls:
 * - deep sleep turns into OFF 4 h after the last key press or 15 min without a Bluetooth link,
 *   and 15 min unlinked while awake turns it off (pwr_full_off_left, pwr_unlinked_off_due)
 * - every power-off lights orange 1 s (deep sleep itself stays dark)
 * - jiggle, auto click and key turbo keep it awake, and stop at 5 % on batteries
 * - start-up over Bluetooth blinks the slot number (pwr_boot_shows_slot)
 * - the power module's LEDs through pwr_leds_overlay, which tells the mouse lock when they end */
#include "app_usb_hid.h"
#include "mousekey.h"
#include "turbo.h"

static TickType_t s_unlinked_at; /* last time linked, start-up, or the last key while pairing */
static uint8_t s_blue_wait;       /* slots 5-8: blue waits for the orange blink (pwr_slot_blink_start) */
static uint32_t s_full_off_left; /* key wake until this long asleep, then off */
static bool s_blinked;           /* a blink above was running at the last LED update */

static void off_begin(TickType_t now, uint16_t orange_ms);

/* After a wake the clock is HSI16 (STOPWUCK), as wake_hold() assumes. */
static void off_orange(void) {
    SysTick->LOAD = 16000U - 1U;
    SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
    GPIOA->BSRR = 1U << LED_ORANGE;
    for (uint32_t ms = 0; ms < OFF_ORANGE_MS;) {
        if (SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) ms++;
    }
    GPIOA->BRR = 1U << LED_ORANGE;
    SysTick->CTRL = 0;
}

/* enter_off, deep sleep: 4 h since the last key press, or 15 min unlinked: orange 1 s, then off
 * as after a switch hold (keys no longer scanned, LPTIM1 no longer wakes it, ULP on; the switch
 * or USB powers on). Returns the new key_wake: false. */
static bool fork_full_off(uint32_t lines) {
    off_orange();
    NVIC_DisableIRQ(LPTIM1_IRQn);
    NVIC_ClearPendingIRQ(LPTIM1_IRQn);
    EXTI->IMR = lines;
    pins_idle();
    PWR->CR |= PWR_CR_ULP;
    return false;
}

/* hybrid_power_tick, start-up: over Bluetooth blue blinks the slot number, as a light press of the
 * switch, instead of 1 s on, which means USB (owner, 2026-12-26) */
static void fork_boot_leds(void) {
    if (!pwr_boot_shows_slot(s_boot_usb, s_cold, hid_alt_preferred())) return;
    hybrid_ble_boot_flash_skip();
    pwr_slot_blink_start(&s_blue, &s_orange, &s_blue_wait, hybrid_ble_slot(), SLOT_BLINK_HALF);
}

/* step(): at 5 % on batteries jiggle, auto click and key turbo stop (no flashes) */
static void fork_repeats_stop(TickType_t now, uint8_t level, bool usb) {
    if (s_state == ST_ON && pwr_repeats_stop(level, usb)) {
        mousekey_repeats_stop(now);
        if (turbo_has_active()) turbo_stop(now, false);
    }
}

/* auto_off_check, before pwr_auto_t is filled: true while unlinked */
static bool fork_auto_off_inputs(TickType_t now, bool usb, uint8_t flags, bool pairing) {
    /* no Bluetooth connection, advertising, pairing or neither (updates excepted); on batteries
     * USB is stopped, so Bluetooth is the transport */
    bool unlinked = !usb && !(flags & BLE_LINK_ST_CONNECTED) && !hybrid_ble_update_active();
    s_unlinked_at = pwr_unlinked_since(unlinked, pairing, now, s_unlinked_at, s_key_at);
    /* jiggle, auto click or key turbo running counts as a key press (they stop at a low battery,
     * in step(), and when no host takes reports, so the other rules still apply) */
    if (mousekey_keeps_awake() || turbo_target()) s_key_at = now;
    return unlinked;
}

/* auto_off_check, replacing its deep sleep: may begin a deep sleep or OFF */
static void fork_auto_off(TickType_t now, bool unlinked, pwr_auto_t *a) {
    a->unlinked = unlinked;
    a->unlinked_ms = now - s_unlinked_at;
    if (pwr_auto_off_due(a)) {
        /* deep sleep: quiet, and any key wakes it, until 4 h after the last key press or 15 min
         * unlinked (then off, orange 1 s); already due: off at once, orange 1 s */
        s_full_off_left = pwr_full_off_left(a);
        s_key_wake = s_full_off_left != 0;
        s_quiet_off = s_key_wake;
        off_begin(now, s_key_wake ? 0 : OFF_ORANGE_MS);
    } else if (pwr_unlinked_off_due(a)) {
        /* 15 min unlinked while keys kept it awake: off, orange 1 s */
        s_key_wake = false;
        s_quiet_off = false;
        off_begin(now, OFF_ORANGE_MS);
    }
}

/* hybrid_power_leds while on: the power module's LEDs over the board's; when its blinks end the
 * mouse lock's periodic flash waits (mousekey_lock_pause) */
static void fork_power_leds(bool *blue, bool *orange) {
    pwr_leds_t l = {
        .blue_busy = pwr_blink_busy(&s_blue),
        .blue_on = s_blue_on,
        /* updates: nRF52 orange 2 blinks/s; STM32 over Bluetooth solid, as in ST's loader and the stub */
        .update = hybrid_ble_update_active(),
        .update_on = hybrid_ble_stm32_updating() || ((xTaskGetTickCount() / pdMS_TO_TICKS(250)) & 1U),
        .warn_busy = pwr_blink_busy(&s_warn.blink),
        .warn_on = s_warn_on,
        .orange_busy = pwr_blink_busy(&s_orange),
        .orange_on = s_orange_on,
    };
    if (pwr_leds_overlay(&l, &s_blinked, blue, orange)) mousekey_lock_pause(xTaskGetTickCount());
}
