#pragma once
#include <time.h>
#include "picture.h"
void board_init(void);
bool rtc_read(time_t *t);
bool rtc_set(time_t t);
bool rtc_alarm(time_t t);
bool panel_supply(bool enable);
bool low_battery(void);
bool display(const uint8_t *frame);
