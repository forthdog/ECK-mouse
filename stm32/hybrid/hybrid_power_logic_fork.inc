/* Mouse fork: hybrid_power_logic.c's additions (hybrid_power_logic_fork.h), included at its end */

static uint32_t left_u32(uint32_t elapsed, uint32_t limit) {
    return elapsed >= limit ? 0U : limit - elapsed;
}

uint32_t pwr_unlinked_since(bool unlinked, bool pairing, uint32_t now, uint32_t since, uint32_t key_at) {
    if (!unlinked) return now;
    return pairing && now - key_at < now - since ? key_at : since;
}

uint32_t pwr_full_off_left(const pwr_auto_t *a) {
    uint32_t left = left_u32(a->idle_ms, PWR_FULL_OFF_MS);
    return a->unlinked ? min_u32(left, left_u32(a->unlinked_ms, PWR_UNLINKED_OFF_MS)) : left;
}

bool pwr_unlinked_off_due(const pwr_auto_t *a) {
    return a->power_saving && a->unlinked && a->unlinked_ms >= PWR_UNLINKED_OFF_MS; /* unlinked: batteries */
}

bool pwr_repeats_stop(uint8_t level, bool usb_power) {
    return !usb_power && level >= PWR_REPEATS_STOP_LEVEL;
}

bool pwr_boot_shows_slot(bool usb_power, bool cold, bool prefer_ble) {
    return usb_power ? prefer_ble : !cold;
}

bool pwr_leds_overlay(const pwr_leds_t *s, bool *was_busy, bool *blue, bool *orange) {
    if (s->blue_busy) {
        *blue = s->blue_on;
        *orange = false;
    }
    if (s->update) *orange = s->update_on;
    if (s->warn_busy) *orange = s->warn_on;
    if (s->orange_busy) *orange = s->orange_on;
    if (*orange) *blue = false; /* stock LED driver: one colour at a time, orange first */
    bool busy = s->blue_busy || s->warn_busy || s->orange_busy;
    bool ended = *was_busy && !busy;
    *was_busy = busy;
    return ended;
}

void pwr_slot_blink_start(pwr_blink_t *blue, pwr_blink_t *orange, uint8_t slot, uint8_t half_steps) {
    if (slot > 4) {
        pwr_blink_start(orange, 1, half_steps);
        slot -= 3; /* the first under the orange */
    } else if (orange->toggles <= 2) {
        orange->toggles = 0;
    }
    pwr_blink_start(blue, slot, half_steps);
}
