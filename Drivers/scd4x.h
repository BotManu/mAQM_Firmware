#ifndef SCD4X_H
#define SCD4X_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SCD4X_IO_OK,
    SCD4X_IO_NACK,
    SCD4X_IO_BUS_LOW,
    SCD4X_IO_FAILED
} Scd4xIoResult;

typedef struct {
    void *context;
    uint32_t (*now_ms)(void *context);
    void (*power)(void *context, bool enabled);
    Scd4xIoResult (*write)(void *context, uint8_t address, const uint8_t *data,
                          size_t length);
    Scd4xIoResult (*read)(void *context, uint8_t address, uint8_t *data,
                         size_t length);
} Scd4xPort;

typedef enum {
    SCD4X_OK,
    SCD4X_IO_ERROR,
    SCD4X_NACK,
    SCD4X_BUS_LOW,
    SCD4X_CRC_ERROR,
    SCD4X_INVALID_SAMPLE,
    SCD4X_READY_TIMEOUT
} Scd4xFault;

typedef struct {
    bool has_sample;
    uint32_t sampled_at_ms;
    uint16_t co2_ppm;
    int32_t temperature_millic;
    uint32_t humidity_millipct;
    Scd4xFault fault;
} Scd4xReading;

typedef enum {
    SCD4X_POWER_OFF,
    SCD4X_BOOTING,
    SCD4X_WAKE_WAIT,
    SCD4X_STOP_WAIT,
    SCD4X_REINIT_WAIT,
    SCD4X_POLL,
    SCD4X_READY_REPLY,
    SCD4X_SAMPLE_REPLY
} Scd4xPhase;

typedef struct {
    Scd4xPort port;
    Scd4xReading reading;
    Scd4xPhase phase;
    uint32_t next_ms;
    uint32_t ready_since_ms;
} Scd4x;

void scd4x_init(Scd4x *sensor, Scd4xPort port);
void scd4x_step(Scd4x *sensor);

#endif
