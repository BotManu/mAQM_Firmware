#ifndef PRODUCT_FLASH_H
#define PRODUCT_FLASH_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t sequence;
    uint32_t interval_ms;
    uint32_t radio_checked_minute;
    uint8_t inversion;
    char radio_id[112];
} ProductSettings;

bool product_flash_load(ProductSettings *settings);
bool product_flash_save(ProductSettings *settings);

#endif
