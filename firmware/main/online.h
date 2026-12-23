#pragma once
#include "feeds.h"
bool online_usb(uint8_t c);
bool online_pending(void);
unsigned online_update(feeds_t *f,bool cold);
