#ifndef PRODUCT_DISPLAY_H
#define PRODUCT_DISPLAY_H

#include "panel.h"
#include "station_snapshot.h"

typedef struct {
    StationSnapshot air;
    ParticulateSnapshot pm;
    bool hdc_valid;
    uint16_t battery_mv;
    uint8_t screen;
    bool inverted;
    bool radio_details;
    const char *radio_id;
    const char *radio_status;
    char date[11];
    char time[6];
} ProductView;

typedef struct {
    Panel panel;
    unsigned partials;
    bool previous_valid;
} ProductDisplay;

void product_display_start(ProductDisplay *display, uint32_t now, const ProductView *view);
PanelResult product_display_step(ProductDisplay *display, uint32_t now);

#endif
