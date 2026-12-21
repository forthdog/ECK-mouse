/* Key turbo API seen by platform/indicators_system.c (stubbed in tests/test_indicators_system.c) */
#include <stdbool.h>
#include "task.h"
bool turbo_has_active(void);
void turbo_stop(TickType_t now, bool shown);
bool turbo_led(TickType_t now, bool *blue, bool *orange);
TickType_t turbo_led_timeout(TickType_t now);
