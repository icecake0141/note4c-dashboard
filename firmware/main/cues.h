#pragma once
#include <stdbool.h>
enum cue { MOVE, APPLY, WAKE };
void cues_init(void);
void cue_play(enum cue cue);
void cues_stop(void);
bool water_start(int level,unsigned *piece);
void water_environment(unsigned value);
bool water_active(void);
unsigned water_progress(void);
void water_volume(int level); // zero requests a fade-out
