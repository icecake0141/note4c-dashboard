#pragma once
#include <stdint.h>
#include <stdbool.h>
typedef struct {
    int year, month, day, hour, minute;
} civil_time_t;
bool draw_datetime(uint8_t *frame, civil_time_t now, bool calendar, int month_offset, bool dark);
