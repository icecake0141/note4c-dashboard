#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { MAX_WORDS=3000, HISTORY_SIZE=100 };
typedef struct {
    uint8_t seen[(MAX_WORDS+7)/8];
    uint16_t remaining, history[HISTORY_SIZE], start, length, cursor;
    uint32_t seed;
} study_t;
unsigned vocab_count(void);
bool draw_word(uint8_t *frame, unsigned id, bool dark);
unsigned study_draw(study_t *s, unsigned count, uint32_t random);
unsigned study_move(study_t *s, unsigned count, int direction);
