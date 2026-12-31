#include "station.h"
#include "debug_log.h"
#include "telemetry.h"

enum {
    REPORT_MS = 1000, CO2_STALE_MS = 90000, PM_STALE_MS = 3600000,
    QUIET_PM_MS = 1800000, ACTIVE_PM_MS = 300000
};

static const char *fault_message(SensorFault fault)
{
    switch (fault) {
    case SENSOR_IO_ERROR: return "I2C transaction failed";
    case SENSOR_NACK: return "I2C address or command NACK";
    case SENSOR_BUS_LOW: return "I2C SDA or SCL low after failed transfer";
    case SENSOR_CRC_ERROR: return "response CRC failed";
    case SENSOR_INVALID_SAMPLE: return "invalid measurement";
    case SENSOR_READY_TIMEOUT: return "measurement readiness timed out";
    case SENSOR_OK: return "measurement recovered";
    }
    return "unknown sensor fault";
}

static void report_sensor(SerialOutput output, uint32_t now, const char *module,
                          SensorReport *previous, SensorFault fault, bool has_sample)
{
    if (fault != previous->fault) {
        DebugLevel level = fault == SENSOR_OK ? DEBUG_INFO : DEBUG_WARN;
        debug_log(output, now, level, module, fault_message(fault));
    } else if (has_sample && !previous->had_sample) {
        debug_log(output, now, DEBUG_INFO, module, "first measurement");
    }
    *previous = (SensorReport){ .fault = fault, .had_sample = has_sample };
}

void station_init(Station *station, Scd4xPort co2, SensirionBus particulate,
                  SerialOutput serial, PanelPort panel, bool (*read_pir)(uint16_t *))
{
    uint32_t now = co2.bus.now_ms(co2.bus.context);
    *station = (Station){
        .serial = serial,
        .last_report_ms = now - REPORT_MS,
        .last_pm_request_ms = now - QUIET_PM_MS,
        .presence = { .read = read_pir, .next_ms = now },
        .display = { .panel = { .port = panel } }
    };
    scd4x_init(&station->co2, co2);
    sen55_init(&station->particulate, particulate);
    debug_log(serial, now, DEBUG_INFO, "station", "boot");
}

static void report_display(Station *station, uint32_t now, DisplayResult result)
{
    switch (result) {
    case DISPLAY_STARTED:
        debug_log(station->serial, now, DEBUG_INFO, "display", "full refresh started");
        break;
    case DISPLAY_DONE:
        debug_log(station->serial, now, DEBUG_INFO, "display", "full refresh complete");
        break;
    case DISPLAY_FAILED:
        debug_log(station->serial, now, DEBUG_WARN, "display", "panel transfer or BUSY failed");
        break;
    case DISPLAY_IDLE:
        break;
    }
}

void station_step(Station *station)
{
    scd4x_step(&station->co2);
    sen55_step(&station->particulate);
    const Scd4xReading *co2 = &station->co2.reading;
    const Sen55Reading *pm = &station->particulate.reading;
    const SensirionBus *bus = &station->co2.port.bus;
    uint32_t now = bus->now_ms(bus->context);
    bool previous_pir_fault = station->presence.fault;
    bool motion = presence_step(&station->presence, now);

    if (motion) {
        debug_log(station->serial, now, DEBUG_INFO, "pir", "motion");
    }
    if (station->presence.fault != previous_pir_fault) {
        bool fault = station->presence.fault;
        debug_log(station->serial, now, fault ? DEBUG_WARN : DEBUG_INFO, "pir",
                  fault ? "read failed" : "read recovered");
    }
    report_sensor(station->serial, now, "scd4x", &station->co2_report,
                  co2->fault, co2->has_sample);
    report_sensor(station->serial, now, "sen55", &station->particulate_report,
                  pm->fault, pm->has_sample);

    StationSnapshot snapshot = {
        .has_sample = co2->has_sample,
        .stale = co2->has_sample && (co2->fault != SENSOR_OK ||
                 now - co2->sampled_at_ms >= CO2_STALE_MS),
        .sampled_at_ms = co2->sampled_at_ms,
        .co2_ppm = co2->co2_ppm,
        .temperature_millic = co2->temperature_millic,
        .humidity_millipct = co2->humidity_millipct
    };
    ParticulateSnapshot particulate = {
        .has_sample = pm->has_sample,
        .stale = pm->has_sample && (pm->fault != SENSOR_OK ||
                 now - pm->sampled_at_ms >= PM_STALE_MS),
        .sampled_at_ms = pm->sampled_at_ms,
        .mass_tenths = { pm->mass_tenths[0], pm->mass_tenths[1],
                         pm->mass_tenths[2], pm->mass_tenths[3] }
    };

    bool pm_pending = station->particulate.phase != SEN55_IDLE && pm->fault == SENSOR_OK;
    report_display(station, now, display_step(&station->display, now, motion,
                                              &snapshot, &particulate, pm_pending));
    uint32_t interval = display_recent_motion(&station->display, now) ?
                        ACTIVE_PM_MS : QUIET_PM_MS;
    if (now - station->last_pm_request_ms >= interval && sen55_request(&station->particulate)) {
        station->last_pm_request_ms = now;
        debug_log(station->serial, now, DEBUG_INFO, "sen55", "PM burst requested");
    }

    if (now - station->last_report_ms >= REPORT_MS) {
        telemetry_publish(station->serial, &snapshot, now);
        telemetry_publish_particulate(station->serial, &particulate, now);
        station->last_report_ms = now;
    }
}
