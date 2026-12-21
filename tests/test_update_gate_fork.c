/* Mouse fork: the update chord's gate for USB firmware writes (update_gate_fork.h) */
#include <assert.h>
#include <stdio.h>

#include "update_gate_fork.h"

#define START BLE_LINK_UPD_START
#define DATA BLE_LINK_UPD_DATA
#define FINISH BLE_LINK_UPD_FINISH
#define RESTART UPDATE_OP_RESTART
#define RECOVERY UPDATE_OP_RECOVERY

static void refuses_all(update_gate_t g, uint32_t now) {
    for (uint8_t op = START; op <= RECOVERY; op++) {
        update_gate_t c = g;
        assert(!update_gate_nrf(&c, op, now));
    }
}

int main(void) {
    const uint32_t t0 = UINT32_MAX - 100000U; // the tick wraps during the chord's 5 min
    const uint32_t end = t0 + BLE_LINK_UPD_ARM_MS;

    update_gate_t g = {0}; // no chord: nothing
    assert(!update_gate_armed(&g, 0));
    refuses_all(g, 0);

    update_gate_arm(&g, t0); // 5 min
    assert(update_gate_armed(&g, t0) && update_gate_armed(&g, end - 1) && !update_gate_armed(&g, end));
    refuses_all(g, end); // not begun in time

    // begun just in time: runs on past the 5 min, the restart ends it
    assert(update_gate_nrf(&g, START, end - 1));
    uint32_t t = end;
    for (int i = 0; i < 100; i++, t += 1000) assert(update_gate_nrf(&g, DATA, t));
    assert(!update_gate_armed(&g, t));          // the DFU loader still needs the chord
    assert(!update_gate_nrf(&g, START, t));     // no other image without it
    assert(!update_gate_nrf(&g, RECOVERY, t));
    assert(update_gate_nrf(&g, FINISH, t));     // a refusal didn't end it
    assert(update_gate_nrf(&g, RESTART, t));
    refuses_all(g, t);

    // 30 s without a command end it; refused ones don't count
    g = (update_gate_t){0};
    update_gate_arm(&g, 0);
    t = BLE_LINK_UPD_ARM_MS - 1;
    assert(update_gate_nrf(&g, START, t));
    update_gate_t c = g;
    assert(update_gate_nrf(&c, DATA, t + UPDATE_GATE_IDLE_MS - 1));
    assert(!update_gate_nrf(&g, START, t + UPDATE_GATE_IDLE_MS - 1));
    refuses_all(g, t + UPDATE_GATE_IDLE_MS);

    // recovery mode begins one too (its restart must get through), but START still needs the chord
    g = (update_gate_t){0};
    update_gate_arm(&g, 0);
    assert(update_gate_nrf(&g, RECOVERY, t));
    assert(!update_gate_nrf(&g, START, t + 1));
    assert(update_gate_nrf(&g, RESTART, t + 2));
    refuses_all(g, t + 3);

    // within the 5 min: everything, but only a beginning opens what outlasts it
    g = (update_gate_t){0};
    update_gate_arm(&g, 0);
    assert(update_gate_nrf(&g, DATA, t));
    refuses_all(g, t + 1);

    puts("update gate tests passed");
    return 0;
}
