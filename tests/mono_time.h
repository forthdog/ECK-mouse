/* Tests: time only moves forward. A test that hands a module an earlier `now` than before gets a
 * huge unsigned age (now - at wraps) and fails far from the cause; this stops at the line instead.
 *
 * Include after the module headers, then wrap the module's functions that take `now` and change
 * its state (inputs, timers; not LED reads, which tests may repeat for earlier moments) with
 * self-named macros (a macro naming itself isn't expanded again, so this calls the real one):
 *     #define turbo_arm(t) turbo_arm(MONO(t))
 * and call mono_reset() where a test starts its clock over (from a reset helper). */
#ifndef MONO_TIME_H
#define MONO_TIME_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "FreeRTOS.h"

static TickType_t s_mono_last;
static int s_mono_set;

static inline void mono_reset(void) { s_mono_set = 0; }

static inline TickType_t mono_check(TickType_t t, const char *file, int line) {
    if (s_mono_set && (int32_t)(t - s_mono_last) < 0) {
        fprintf(stderr, "%s:%d: time went back, %lu after %lu\n", file, line,
                (unsigned long)t, (unsigned long)s_mono_last);
        abort();
    }
    s_mono_last = t;
    s_mono_set = 1;
    return t;
}

#define MONO(t) mono_check((t), __FILE__, __LINE__)

#endif /* MONO_TIME_H */
