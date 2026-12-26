/* Mouse fork: hybrid_ble.c's additions seen by other files (included at the end of hybrid_ble.h;
 * defined in hybrid_ble_fork.inc). */
#ifndef HYBRID_BLE_FORK_H
#define HYBRID_BLE_FORK_H

#include <stdbool.h>
#include <stdint.h>

/* Firmware writes over USB (VIA's DFU jump and the bootloader key: hybrid.c's board_bootloader_jump;
 * the nRF52 update command: via/eck_via_controls.c) only within BLE_LINK_UPD_ARM_MS (5 min) of the
 * update chord on the keyboard (Fn + chord key + U, by position: a host can't fake it), as
 * Bluetooth updates already were (owner, 2026-12-09). RAM only: off at start-up, and entering the
 * DFU loader restarts the chip, so each USB write session needs the chord again. */
bool hybrid_update_allowed(void);
/* The nRF52 update command's operation op: the chord to begin one, then until its end (update_gate_fork.h) */
bool hybrid_nrf_update_allowed(uint8_t op);

/* No 1 s blue after this start-up: the slot number is shown instead (hybrid_power_fork.inc) */
void hybrid_ble_boot_flash_skip(void);

#endif /* HYBRID_BLE_FORK_H */
