#ifndef SEN55_H
#define SEN55_H

#include "sensirion_bus.h"

enum { SEN55_BATCH_SAMPLES = 15 };

typedef struct {
    bool has_sample;
    uint32_t sampled_at_ms;
    uint16_t mass_tenths[4];
    SensorFault fault;
} Sen55Reading;

typedef enum {
    SEN55_IDLE, SEN55_RESET, SEN55_START, SEN55_POLL,
    SEN55_READY_REPLY, SEN55_SAMPLE_REPLY, SEN55_STOP
} Sen55Phase;

typedef struct {
    SensirionBus bus;
    Sen55Reading reading;
    Sen55Phase phase;
    uint32_t next_ms;
    uint32_t boot_ms;
    uint32_t started_ms;
    uint16_t samples[4][SEN55_BATCH_SAMPLES];
    unsigned count;
    bool initialized;
    bool reset_to_idle;
} Sen55;

void sen55_init(Sen55 *sensor, SensirionBus bus);
bool sen55_request(Sen55 *sensor);
void sen55_step(Sen55 *sensor);

#endif
