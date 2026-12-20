#include "controller.h"

void clock_toggle(controller_t *c) {
    c->clock_requested = !(c->clock_requested || c->calendar_requested);
    c->calendar_requested = false;
    c->timed = false;
}

void calendar_press(controller_t *c, int direction) {
    if (direction != -1 && direction != 1) return;
    if (!c->calendar_requested && direction == 1) return;
    c->month_offset = c->calendar_requested ? c->month_offset + direction : 0;
    c->clock_requested = false;
    c->calendar_requested = c->month_dirty = true;
    c->timed = false;
}

void button_sample(controller_t *c, uint64_t now_ms, bool down) {
    if (down != c->raw_down) {
        c->raw_down = down;
        c->edge_ms = now_ms;
    }
    if (now_ms - c->edge_ms >= 40 && c->held != down) {
        c->held = down;
        if (down) clock_toggle(c);
    }
}

action_t next_action(controller_t *c, int64_t now_ms, int64_t minute) {
    if (c->timed && now_ms >= c->deadline_ms) {
        c->clock_requested = false;
        c->calendar_requested = false;
        c->timed = false;
    }
    if (c->pending != IDLE) return IDLE;
    if (c->calendar_requested) {
        if (!c->month_dirty && c->minute/1440 == minute/1440) return IDLE;
        c->minute = minute;
        c->month_dirty = false;
        return c->pending = SHOW_MONTH;
    }
    if (c->clock_requested) {
        if (c->panel_clock && c->minute == minute && c->timed) return IDLE;
        c->minute = minute;
        return c->pending = SHOW_CLOCK;
    }
    if (c->panel_clock) return c->pending = RESTORE_PAGE;
    return (c->held || c->raw_down) ? IDLE : SLEEP_READY;
}

void panel_done(controller_t *c, int64_t now_ms) {
    if (c->pending == IDLE) return;
    c->panel_clock = c->pending == SHOW_CLOCK || c->pending == SHOW_MONTH;
    if (!c->timed && ((c->pending == SHOW_CLOCK && c->clock_requested) ||
        (c->pending == SHOW_MONTH && c->calendar_requested && !c->month_dirty))) {
        c->deadline_ms = now_ms + 60000;
        c->timed = true;
    }
    c->pending = IDLE;
}
