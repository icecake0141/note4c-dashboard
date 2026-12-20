#pragma once
#include <stdbool.h>
#include <stdint.h>

// NOTE4-style volatile ring. Only record durations, counters and battery readings.
// Durations are disjoint wall-clock phases, including retries in radio_ms.
enum { POWER_HISTORY=32 };
typedef struct {
    uint32_t awake_ms, radio_ms, draw_ms, sleep_s;
    uint16_t start_mv, end_mv;
    uint8_t connections, refreshes, manual;
} power_cycle_t;
typedef struct {
    power_cycle_t rows[POWER_HISTORY];
    unsigned next, count;
} power_log_t;

static inline bool save_cycle(power_log_t *log,power_cycle_t row){
    if(row.radio_ms>row.awake_ms || row.draw_ms>row.awake_ms-row.radio_ms)return false;
    log->rows[log->next]=row;
    log->next=(log->next+1)%POWER_HISTORY;
    if(log->count<POWER_HISTORY)log->count++;
    return true;
}
static inline const power_cycle_t *recent_cycle(const power_log_t *log,unsigned age){
    if(age>=log->count)return 0;
    return &log->rows[(log->next+POWER_HISTORY-1-age)%POWER_HISTORY];
}
