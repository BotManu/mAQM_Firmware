#include "telemetry.h"

#include <inttypes.h>
#include <stdio.h>

bool telemetry_publish(SerialOutput output, const StationSnapshot *snapshot,
                       uint32_t now_ms)
{
    return telemetry_publish_product(output, snapshot, true, now_ms);
}

bool telemetry_publish_product(SerialOutput output, const StationSnapshot *snapshot,
                               bool hdc_valid, uint32_t now_ms)
{
    char line[128];
    int length;

    if (!snapshot->has_sample) {
        length = snprintf(line, sizeof line, "T,1,%" PRIu32 ",unavailable,,,,\r\n",
                          now_ms);
    } else if (hdc_valid) {
        length = snprintf(line, sizeof line,
                          "T,1,%" PRIu32 ",%s,%" PRIu32 ",%u,%" PRId32 ",%" PRIu32 "\r\n",
                          now_ms, snapshot->stale ? "stale" : "valid",
                          snapshot->sampled_at_ms, (unsigned)snapshot->co2_ppm,
                          snapshot->temperature_millic, snapshot->humidity_millipct);
    } else {
        length = snprintf(line, sizeof line, "T,1,%" PRIu32 ",%s,%" PRIu32 ",%u,,\r\n",
                          now_ms, snapshot->stale ? "stale" : "valid",
                          snapshot->sampled_at_ms, (unsigned)snapshot->co2_ppm);
    }

    return length > 0 && (size_t)length < sizeof line &&
           output.write(output.context, line, (size_t)length);
}

bool telemetry_publish_particulate(SerialOutput output, const ParticulateSnapshot *snapshot,
                                   uint32_t now_ms)
{
    char line[128];
    int length;

    if (!snapshot->has_sample) {
        length = snprintf(line, sizeof line, "P,1,%" PRIu32 ",unavailable,,,,,\r\n",
                          now_ms);
    } else {
        length = snprintf(line, sizeof line,
                          "P,1,%" PRIu32 ",%s,%" PRIu32 ",%u,%u,%u,%u\r\n",
                          now_ms, snapshot->stale ? "stale" : "valid",
                          snapshot->sampled_at_ms, (unsigned)snapshot->mass_tenths[0],
                          (unsigned)snapshot->mass_tenths[1],
                          (unsigned)snapshot->mass_tenths[2],
                          (unsigned)snapshot->mass_tenths[3]);
    }

    return length > 0 && (size_t)length < sizeof line &&
           output.write(output.context, line, (size_t)length);
}

bool telemetry_publish_hdc(SerialOutput output, const StationSnapshot *snapshot,
                           bool valid, uint32_t now_ms)
{
    char line[80];
    int length = valid ?
        snprintf(line, sizeof line, "H,1,%" PRIu32 ",valid,%" PRId32 ",%" PRIu32 "\r\n",
                 now_ms, snapshot->temperature_millic, snapshot->humidity_millipct) :
        snprintf(line, sizeof line, "H,1,%" PRIu32 ",unavailable,,\r\n", now_ms);
    return length > 0 && (size_t)length < sizeof line &&
           output.write(output.context, line, (size_t)length);
}
