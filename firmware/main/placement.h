#pragma once
#include "sdkconfig.h"
#include "esp_attr.h"
#if CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY
#define N4C_LARGE EXT_RAM_BSS_ATTR
#include "esp_heap_caps.h"
#include "esp_log.h"
static inline void memory_sample(const char *phase){
    const unsigned internal=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
    ESP_LOGI("N4Cmem","%s internal=%u low=%u largest=%u dma_largest=%u external=%u",phase,
        (unsigned)heap_caps_get_free_size(internal),
        (unsigned)heap_caps_get_minimum_free_size(internal),
        (unsigned)heap_caps_get_largest_free_block(internal),
        (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
}
#else
#define N4C_LARGE
#define memory_sample(phase) ((void)0)
#endif
