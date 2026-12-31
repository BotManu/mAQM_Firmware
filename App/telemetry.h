#ifndef TELEMETRY_H
#define TELEMETRY_H

#include "serial_output.h"
#include "station_snapshot.h"

bool telemetry_publish(SerialOutput output, const StationSnapshot *snapshot,
                       uint32_t now_ms);
bool telemetry_publish_particulate(SerialOutput output, const ParticulateSnapshot *snapshot,
                                   uint32_t now_ms);

#endif
