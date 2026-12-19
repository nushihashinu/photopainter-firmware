#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define BMP_BYTES (480*800*3+54)
#define FRAME_BYTES (800*480/2)
bool decode(const uint8_t *bmp, size_t n, uint8_t *frame, bool reverse, bool mark);
static inline bool battery_mark(unsigned pct, bool charging) {
    return pct <= 20 && !charging;
}
static inline int delay_seconds(bool success, bool retry, int minutes, int today) {
    if (!success) return retry ? 3600 : 600;
    return minutes ? minutes*60 : 86400-today;
}
