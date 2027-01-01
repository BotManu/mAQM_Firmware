#ifndef TELEMETRY_H
#define TELEMETRY_H

#include "serial_output.h"
#include "station_snapshot.h"

bool telemetry_publish(SerialOutput output, const StationSnapshot *snapshot,
                       uint32_t now_ms);
bool telemetry_publish_product(SerialOutput output, const StationSnapshot *snapshot,
                               bool hdc_valid, uint32_t now_ms);
bool telemetry_publish_particulate(SerialOutput output, const ParticulateSnapshot *snapshot,
                                   uint32_t now_ms);
bool telemetry_publish_hdc(SerialOutput output, const StationSnapshot *snapshot,
                           bool valid, uint32_t now_ms);

#endif
