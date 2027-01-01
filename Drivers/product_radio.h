#ifndef PRODUCT_RADIO_H
#define PRODUCT_RADIO_H

#include "product_flash.h"

typedef enum { RADIO_SLEEP, RADIO_WAKE, RADIO_ID, RADIO_MODE, RADIO_JOIN, RADIO_CONFIRM } RadioPhase;
typedef enum { RADIO_NO_RESULT, RADIO_ID_READ, RADIO_JOINED, RADIO_JOIN_FAILED,
               RADIO_SLEEP_FAILED, RADIO_ID_FAILED } RadioResult;
typedef struct {
    RadioPhase phase;
    uint32_t deadline;
    bool join;
    bool startup;
    unsigned fields;
    unsigned length;
    char line[96];
    char identity[112];
    char joined_status[36];
} ProductRadio;

void product_radio_request(ProductRadio *radio, uint32_t now, bool join, bool startup);
RadioResult product_radio_step(ProductRadio *radio, uint32_t now, ProductSettings *settings);

#endif
