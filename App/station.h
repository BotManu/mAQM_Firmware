#ifndef STATION_H
#define STATION_H

#include "scd4x.h"
#include "sen55.h"
#include "display.h"
#include "presence.h"
#include "serial_output.h"

typedef struct {
    SensorFault fault;
    bool had_sample;
} SensorReport;

typedef struct {
    Scd4x co2;
    Sen55 particulate;
    Presence presence;
    Display display;
    SerialOutput serial;
    uint32_t last_report_ms;
    uint32_t last_pm_request_ms;
    SensorReport co2_report;
    SensorReport particulate_report;
} Station;

void station_init(Station *station, Scd4xPort co2, SensirionBus particulate,
                  SerialOutput serial, PanelPort panel, bool (*read_pir)(uint16_t *));
void station_step(Station *station);

#endif
