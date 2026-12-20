#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { IDLE, SHOW_CLOCK, SHOW_MONTH, RESTORE_PAGE, SLEEP_READY } action_t;
typedef struct {
    bool clock_requested, timed, panel_clock;
    bool calendar_requested, month_dirty;
    int month_offset;
    action_t pending;
    int64_t minute, deadline_ms;
    unsigned page;
    bool held;
    uint64_t edge_ms;
    bool raw_down;
} controller_t;

// Call on a button wake or a debounced press. The retained page stays immutable.
void clock_toggle(controller_t *c);
// Pass -1 for Up and +1 for Down after debouncing.
void calendar_press(controller_t *c, int direction);
void button_sample(controller_t *c, uint64_t now_ms, bool down);
// minute is local civil minutes including date, or -1 if time is unavailable.
action_t next_action(controller_t *c, int64_t now_ms, int64_t minute);
// Acknowledge only after the panel has completed its refresh.
void panel_done(controller_t *c, int64_t now_ms);
