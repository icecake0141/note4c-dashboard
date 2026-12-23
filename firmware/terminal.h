#pragma once
#include "controller.h"
#include "battery.h"
#include "schedule.h"
#include "vocabulary.h"
#include <stddef.h>

enum { FRAME_BYTES = 30000, FRAME_COUNT = 30 };
enum period { WEEK, ONE_MONTH, HALF_YEAR, ONE_DAY, PERIOD_COUNT };
enum { KEY_FRONT=1, KEY_UP=2, KEY_DOWN=4, POLL_MS=10, FILTER_MS=40, HOLD_MS=800 };
typedef struct {
    unsigned raw,stable;
    bool armed,blocked,water_requested;
    int64_t changed,pressed;
} keys_t;
typedef struct {
    const uint8_t *data;
    size_t length;
    unsigned words;
} catalog_t;
typedef struct {
    controller_t input;
    study_t study;
    enum page base, view;
    unsigned word, saved_word;
    bool manual, dark;
    bool dashboard,menu;
    battery_t battery;
    unsigned selection;
    enum period period;
    keys_t keys;
    int64_t manual_until;
} terminal_t;

// One owner. The active buffer is immutable until display_complete().
enum { SETTLE_MS=250, MAX_BATCH_MS=800 };
typedef struct {
    uint8_t buffers[2][FRAME_BYTES];
    unsigned active;
    bool known,busy,queued;
    bool deferred;
    int64_t due_ms, limit_ms;
} display_t;
// Defer manual page turns only. Pump on the same task after scanning input.
void display_turn(display_t *d,int64_t now);
bool display_pump(display_t *d,const catalog_t *catalog,const terminal_t *t,int64_t now);
bool display_settled(const display_t *d);
void display_queue(display_t *d,const uint8_t *image);
const uint8_t *display_begin(display_t *d);
void display_complete(display_t *d,bool success);
// Monotonic milliseconds. A set bit means pressed. Returns true on a UI change.
bool terminal_scan(terminal_t *t,const catalog_t *c,int64_t now,unsigned mask);

// A scan event with no previous or current key is the manual view timeout.
// Compose the sleeping footer on return instead of starting a second idle period.
static inline int64_t dashboard_idle_deadline(int64_t now,unsigned last,unsigned mask,bool synced){
    return (last || mask || synced) ? now+60000 : now;
}

bool open_catalog(catalog_t *catalog, const uint8_t *data, size_t length);
bool render_page(const catalog_t *catalog, const terminal_t *t, uint8_t *frame);
// Compose the final retained image. This does not put the MCU to sleep.
bool render_sleep_page(const catalog_t *catalog, const terminal_t *t, uint8_t *frame);
void draw_sleep_icon(const terminal_t *t,uint8_t *frame);
unsigned minutes_to_update(unsigned now, unsigned sunrise, unsigned sunset);
void scheduled_view(terminal_t *t, const catalog_t *catalog, unsigned minute,
                    unsigned sunrise, unsigned sunset, unsigned available,
                    unsigned fresh, uint32_t random);
void browse(terminal_t *t, const catalog_t *catalog, int direction);
void restore_view(terminal_t *t);
