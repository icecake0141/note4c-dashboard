#pragma once
#include <stdint.h>
#include "esp_err.h"
esp_err_t panel_init(void);
esp_err_t panel_draw(const uint8_t *frame);
esp_err_t panel_partial(const uint8_t *transitions);
