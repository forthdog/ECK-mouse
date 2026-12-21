/* Mouse lock API seen by board/indicators_system.c (stubbed in tests/test_indicators_system.c) */
#ifndef HHKB_MOCK_MOUSEKEY_H
#define HHKB_MOCK_MOUSEKEY_H
#include <stdbool.h>
#include "task.h"
void mousekey_lock_set(bool on, TickType_t now);
bool mousekey_locked(void);
typedef struct {
    bool orange_shown, orange, blue_shown, blue;
    TickType_t left;
} mousekey_lock_leds_t;
bool mousekey_lock_leds(TickType_t now, mousekey_lock_leds_t *o);
bool mousekey_jiggling(void);
void mousekey_jiggle_off(void);
bool mousekey_host_set(bool awake);
void mousekey_host_lost(TickType_t now);
bool mousekey_jiggle_led(TickType_t now, bool busy, bool *blue, bool *orange);
bool keyboard_globe_held(void); /* set by the indicator test */
#endif
