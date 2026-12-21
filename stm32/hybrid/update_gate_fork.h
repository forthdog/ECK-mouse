/* Mouse fork: when firmware writes over USB are allowed (hybrid_ble_fork.h). Entering the DFU loader
 * needs the update chord within BLE_LINK_UPD_ARM_MS. An nRF52 update needs it only to begin (START or
 * RECOVERY), as Bluetooth updates do: what follows may outlast it, until RESTART or 30 s without a
 * command. START fixed the image's size and MD5, so the rest can only complete that image. */
#ifndef UPDATE_GATE_FORK_H
#define UPDATE_GATE_FORK_H

#include <stdbool.h>
#include <stdint.h>

#include "ble_link.h"

#define UPDATE_GATE_IDLE_MS 30000U /* as the nRF52's BUPD_IDLE_MS */
/* VIA's nRF52 update operations that aren't link frames (eck_via_controls.c) */
#define UPDATE_OP_RESTART 4U
#define UPDATE_OP_RECOVERY 5U

typedef struct {
    bool armed, open;           /* chord pressed; nRF52 update begun */
    uint32_t armed_at, used_at; /* ms: the chord; the update's last command */
} update_gate_t;

static inline void update_gate_arm(update_gate_t *g, uint32_t now) {
    g->armed = true;
    g->armed_at = now;
}

static inline bool update_gate_armed(const update_gate_t *g, uint32_t now) {
    return g->armed && now - g->armed_at < BLE_LINK_UPD_ARM_MS;
}

/* May this nRF52 update operation run now? */
static inline bool update_gate_nrf(update_gate_t *g, uint8_t op, uint32_t now) {
    bool begins = op == BLE_LINK_UPD_START || op == UPDATE_OP_RECOVERY;
    bool open = g->open && now - g->used_at < UPDATE_GATE_IDLE_MS;
    if (!update_gate_armed(g, now) && (begins || !open)) return false;
    g->open = begins || (open && op != UPDATE_OP_RESTART);
    g->used_at = now;
    return true;
}

#endif /* UPDATE_GATE_FORK_H */
