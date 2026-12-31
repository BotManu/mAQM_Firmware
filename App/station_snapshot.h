#ifndef STATION_SNAPSHOT_H
#define STATION_SNAPSHOT_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool has_sample;
    bool stale;
    uint32_t sampled_at_ms;
    uint16_t co2_ppm;
    int32_t temperature_millic;
    uint32_t humidity_millipct;
} StationSnapshot;

typedef struct {
    bool has_sample;
    bool stale;
    uint32_t sampled_at_ms;
    uint16_t mass_tenths[4];
} ParticulateSnapshot;

#endif
