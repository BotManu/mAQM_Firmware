#ifndef STATION_H
#define STATION_H

#include "scd4x.h"
#include "serial_output.h"

typedef struct {
    Scd4x co2;
    SerialOutput serial;
    uint32_t last_report_ms;
    Scd4xFault reported_fault;
    bool reported_sample;
} Station;

void station_init(Station *station, Scd4xPort co2, SerialOutput serial);
void station_step(Station *station);

#endif
