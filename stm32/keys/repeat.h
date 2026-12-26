/* Shared by mouse auto click (keys/mousekey.c) and key turbo (keys/turbo.c): the two rates, their
 * press / release rhythm and LED flash, and "flash N times" patterns. */
#ifndef REPEAT_H
#define REPEAT_H

#include <stdbool.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

/* Two rates, set by the global mouse speed (ACCEL0, Fn+A; mousekey_slow()): standard (the
 * start-up speed) 28 per second (27.8: a 36 ms period), 18 ms down and 18 ms up; slow 12 per
 * second (11.9: 84 ms), 42 ms down and 42 ms up. A repeater keeps its phase's start and the rate it started with. */
#define REPEAT_FAST_PERIOD_MS 36U /* owner, 2026-12-15; was 40 (25 per second), 33 in claude.135-136 */
#define REPEAT_SLOW_PERIOD_MS 84U /* owner, 2026-12-25: as macOS's default key repeat (83.3 ms); was 100 */
#define REPEAT_FLASH_MS 10U /* the LED: lit for the first 10 ms of each press */
typedef struct {
    TickType_t at; /* the phase's start */
    bool slow;     /* the rate it started with */
} repeat_t;
/* From now, starting with a press, at the current rate */
void repeat_start(repeat_t *r, TickType_t now);
/* True while pressed (the rate changed: from now, with a press); *left: ticks to the next edge */
bool repeat_step(repeat_t *r, TickType_t now, TickType_t *left);
/* The LED: true for the first 10 ms of each press; *left: ticks to the next change */
bool repeat_lit(const repeat_t *r, TickType_t now, TickType_t *left);

#define REPEAT_BLINK_HALF_MS 100U
/* Dark and lit halves, REPEAT_BLINK_HALF_MS each, t after their start: true in every second one; *left:
 * ticks to the next */
bool repeat_half(TickType_t t, TickType_t *left);

/* N flashes, 100 ms off / 100 ms on (dark first), from `at`; n = 0: none */
typedef struct {
    uint8_t n;
    TickType_t at;
} repeat_blink_t;
void repeat_blink_start(repeat_blink_t *b, uint8_t n, TickType_t now);
/* The flashes now; false (and n = 0) once over or none */
bool repeat_blink(repeat_blink_t *b, TickType_t now, bool *on, TickType_t *left);
/* When the flashes end (meaningful while n > 0) */
TickType_t repeat_blink_end(const repeat_blink_t *b);

#endif /* REPEAT_H */
