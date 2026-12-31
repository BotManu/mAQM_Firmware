#include "sen55.h"

enum {
    ADDRESS = 0x69,
    RESET = 0xd304,
    START = 0x0021,
    STOP = 0x0104,
    GET_READY = 0x0202,
    READ_MEASUREMENTS = 0x03c4,
    BOOT_MS = 5000,
    RESET_MS = 200,
    RESPONSE_MS = 20,
    WARMUP_MS = 60000,
    BURST_MS = 75000,
    SAMPLE_MS = 950,
    POLL_MS = 200,
    RETRY_MS = 5000
};

static uint32_t now_ms(const Sen55 *sensor)
{
    return sensor->bus.now_ms(sensor->bus.context);
}

static void schedule(Sen55 *sensor, Sen55Phase phase, uint32_t delay)
{
    sensor->phase = phase;
    sensor->next_ms = now_ms(sensor) + delay;
}

static bool check(Sen55 *sensor, SensorFault fault)
{
    if (fault == SENSOR_OK) {
        return true;
    }
    sensor->reading.fault = fault;
    sensor->initialized = false;
    schedule(sensor, SEN55_STOP, 0);
    return false;
}

static uint16_t median(uint16_t *values, unsigned count)
{
    for (unsigned i = 1; i < count; ++i) {
        uint16_t value = values[i];
        unsigned j = i;
        while (j > 0 && values[j - 1] > value) {
            values[j] = values[j - 1];
            --j;
        }
        values[j] = value;
    }
    return (uint16_t)(((unsigned)values[count / 2] + values[(count - 1) / 2]) / 2);
}

static void finish(Sen55 *sensor, uint32_t now)
{
    if (sensor->count >= 8) {
        for (unsigned channel = 0; channel < 4; ++channel) {
            sensor->reading.mass_tenths[channel] = median(sensor->samples[channel], sensor->count);
        }
        sensor->reading.has_sample = true;
        sensor->reading.sampled_at_ms = now;
        sensor->reading.fault = SENSOR_OK;
    } else {
        sensor->reading.fault = SENSOR_INVALID_SAMPLE;
    }
    schedule(sensor, SEN55_STOP, 0);
}

static void read_ready(Sen55 *sensor)
{
    uint16_t ready;
    if (!check(sensor, sensirion_read_words(sensor->bus, ADDRESS, &ready, 1))) {
        return;
    }
    if ((ready & 1u) == 0) {
        schedule(sensor, SEN55_POLL, POLL_MS);
    } else if (check(sensor, sensirion_command(sensor->bus, ADDRESS, READ_MEASUREMENTS))) {
        schedule(sensor, SEN55_SAMPLE_REPLY, RESPONSE_MS);
    }
}

static void read_sample(Sen55 *sensor)
{
    uint16_t words[8];
    if (!check(sensor, sensirion_read_words(sensor->bus, ADDRESS, words, 8))) {
        return;
    }
    bool valid = true;
    for (unsigned i = 0; i < 4; ++i) {
        valid = valid && words[i] != UINT16_MAX;
    }
    if (valid && sensor->count < SEN55_BATCH_SAMPLES) {
        for (unsigned i = 0; i < 4; ++i) {
            sensor->samples[i][sensor->count] = words[i];
        }
        sensor->count++;
    }
    schedule(sensor, SEN55_POLL, SAMPLE_MS);
}

void sen55_init(Sen55 *sensor, SensirionBus bus)
{
    *sensor = (Sen55){ .bus = bus, .boot_ms = bus.now_ms(bus.context) };
}

bool sen55_request(Sen55 *sensor)
{
    if (sensor->phase != SEN55_IDLE || now_ms(sensor) - sensor->boot_ms < BOOT_MS ||
        now_ms(sensor) - sensor->next_ms > UINT32_MAX / 2) {
        return false;
    }
    schedule(sensor, sensor->initialized ? SEN55_START : SEN55_RESET, 0);
    return true;
}

void sen55_step(Sen55 *sensor)
{
    uint32_t now = now_ms(sensor);
    if (sensor->phase >= SEN55_POLL && sensor->phase <= SEN55_SAMPLE_REPLY &&
        now - sensor->started_ms >= BURST_MS) {
        finish(sensor, now);
    }
    if (now - sensor->next_ms > UINT32_MAX / 2) {
        return;
    }

    switch (sensor->phase) {
    case SEN55_IDLE:
        break;
    case SEN55_RESET: {
        SensorFault fault = sensirion_command(sensor->bus, ADDRESS, RESET);
        if (fault == SENSOR_OK) {
            sensor->initialized = true;
            schedule(sensor, sensor->reset_to_idle ? SEN55_IDLE : SEN55_START, RESET_MS);
            sensor->reset_to_idle = false;
        } else {
            sensor->reading.fault = fault;
            schedule(sensor, SEN55_RESET, RETRY_MS);
        }
        break;
    }
    case SEN55_START:
        if (check(sensor, sensirion_command(sensor->bus, ADDRESS, START))) {
            sensor->count = 0;
            sensor->started_ms = now_ms(sensor);
            schedule(sensor, SEN55_POLL, WARMUP_MS);
        }
        break;
    case SEN55_POLL:
        if (check(sensor, sensirion_command(sensor->bus, ADDRESS, GET_READY))) {
            schedule(sensor, SEN55_READY_REPLY, RESPONSE_MS);
        }
        break;
    case SEN55_READY_REPLY:
        read_ready(sensor);
        break;
    case SEN55_SAMPLE_REPLY:
        read_sample(sensor);
        break;
    case SEN55_STOP: {
        SensorFault fault = sensirion_command(sensor->bus, ADDRESS, STOP);
        if (fault == SENSOR_OK) {
            schedule(sensor, SEN55_IDLE, RESET_MS);
        } else {
            sensor->reading.fault = fault;
            sensor->initialized = false;
            /* Reset rather than leave a potentially running fan unattended. */
            sensor->reset_to_idle = true;
            schedule(sensor, SEN55_RESET, RETRY_MS);
        }
        break;
    }
    }
}
