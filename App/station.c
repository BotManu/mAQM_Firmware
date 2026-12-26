#include "station.h"
#include "debug_log.h"
#include "telemetry.h"

enum { REPORT_MS = 1000, STALE_MS = 8000 };

static const char *fault_message(Scd4xFault fault)
{
    switch (fault) {
    case SCD4X_IO_ERROR: return "I2C transaction failed";
    case SCD4X_NACK: return "I2C address or command NACK";
    case SCD4X_BUS_LOW: return "I2C SDA or SCL low after failed transfer";
    case SCD4X_CRC_ERROR: return "response CRC failed";
    case SCD4X_INVALID_SAMPLE: return "invalid measurement";
    case SCD4X_READY_TIMEOUT: return "measurement readiness timed out";
    case SCD4X_OK: return "measurement recovered";
    }
    return "unknown sensor fault";
}

void station_init(Station *station, Scd4xPort co2, SerialOutput serial)
{
    uint32_t now = co2.now_ms(co2.context);
    *station = (Station){ .serial = serial, .last_report_ms = now - REPORT_MS };
    scd4x_init(&station->co2, co2);
    debug_log(serial, now, DEBUG_INFO, "station", "boot");
}

void station_step(Station *station)
{
    scd4x_step(&station->co2);
    const Scd4xReading *reading = &station->co2.reading;
    const Scd4xPort *port = &station->co2.port;
    uint32_t now = port->now_ms(port->context);

    if (reading->fault != station->reported_fault) {
        DebugLevel level = reading->fault == SCD4X_OK ? DEBUG_INFO : DEBUG_WARN;
        debug_log(station->serial, now, level, "scd4x", fault_message(reading->fault));
        station->reported_fault = reading->fault;
    } else if (reading->has_sample && !station->reported_sample) {
        debug_log(station->serial, now, DEBUG_INFO, "scd4x", "first measurement");
    }
    station->reported_sample = reading->has_sample;

    if (now - station->last_report_ms >= REPORT_MS) {
        StationSnapshot snapshot = {
            .has_sample = reading->has_sample,
            .stale = reading->fault != SCD4X_OK ||
                     now - reading->sampled_at_ms >= STALE_MS,
            .sampled_at_ms = reading->sampled_at_ms,
            .co2_ppm = reading->co2_ppm,
            .temperature_millic = reading->temperature_millic,
            .humidity_millipct = reading->humidity_millipct
        };
        telemetry_publish(station->serial, &snapshot, now);
        station->last_report_ms = now;
    }
}
