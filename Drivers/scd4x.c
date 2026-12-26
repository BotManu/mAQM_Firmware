#include "scd4x.h"

enum {
    ADDRESS = 0x62,
    WAKE_UP = 0x36F6,
    STOP_PERIODIC = 0x3F86,
    REINIT = 0x3646,
    START_PERIODIC = 0x21B1,
    GET_DATA_READY = 0xE4B8,
    READ_MEASUREMENT = 0xEC05,
    POWER_OFF_MS = 1000,
    BOOT_MS = 5000,
    WAKE_MS = 20,
    STOP_MS = 500,
    REINIT_MS = 20,
    MEASUREMENT_MS = 5000,
    RESPONSE_MS = 2,
    POLL_MS = 250,
    READY_TIMEOUT_MS = 12000
};

static void schedule(Scd4x *sensor, Scd4xPhase phase, uint32_t delay_ms)
{
    sensor->phase = phase;
    sensor->next_ms = sensor->port.now_ms(sensor->port.context) + delay_ms;
}

static void restart(Scd4x *sensor, Scd4xFault fault)
{
    sensor->reading.fault = fault;
    sensor->port.power(sensor->port.context, false);
    schedule(sensor, SCD4X_POWER_OFF, POWER_OFF_MS);
}

static bool check_io(Scd4x *sensor, Scd4xIoResult result)
{
    switch (result) {
    case SCD4X_IO_OK:
        return true;
    case SCD4X_IO_NACK:
        restart(sensor, SCD4X_NACK);
        break;
    case SCD4X_IO_BUS_LOW:
        restart(sensor, SCD4X_BUS_LOW);
        break;
    case SCD4X_IO_FAILED:
        restart(sensor, SCD4X_IO_ERROR);
        break;
    }
    return false;
}

static bool send_command(Scd4x *sensor, uint16_t command, bool allow_nack)
{
    const uint8_t bytes[] = { (uint8_t)(command >> 8), (uint8_t)command };
    Scd4xIoResult result =
        sensor->port.write(sensor->port.context, ADDRESS, bytes, sizeof bytes);
    return (allow_nack && result == SCD4X_IO_NACK) || check_io(sensor, result);
}

static uint8_t word_crc(const uint8_t *bytes)
{
    uint8_t crc = 0xff;
    for (size_t byte = 0; byte < 2; ++byte) {
        crc ^= bytes[byte];
        for (unsigned bit = 0; bit < 8; ++bit) {
            unsigned next = (unsigned)crc << 1;
            crc = (uint8_t)((crc & 0x80) ? next ^ 0x31 : next);
        }
    }
    return crc;
}

static bool read_words(Scd4x *sensor, uint16_t *words, size_t count)
{
    uint8_t bytes[9];
    if (!check_io(sensor, sensor->port.read(sensor->port.context, ADDRESS,
                                           bytes, count * 3))) {
        return false;
    }

    for (size_t i = 0; i < count; ++i) {
        const uint8_t *word = &bytes[i * 3];
        if (word_crc(word) != word[2]) {
            restart(sensor, SCD4X_CRC_ERROR);
            return false;
        }
        words[i] = (uint16_t)((uint16_t)word[0] << 8 | word[1]);
    }
    return true;
}

static void read_ready(Scd4x *sensor)
{
    uint16_t status;
    if (!read_words(sensor, &status, 1)) {
        return;
    }

    if ((status & 0x07ff) != 0) {
        if (send_command(sensor, READ_MEASUREMENT, false)) {
            schedule(sensor, SCD4X_SAMPLE_REPLY, RESPONSE_MS);
        }
    } else if (sensor->port.now_ms(sensor->port.context) -
                   sensor->ready_since_ms >= READY_TIMEOUT_MS) {
        restart(sensor, SCD4X_READY_TIMEOUT);
    } else {
        schedule(sensor, SCD4X_POLL, POLL_MS);
    }
}

static void read_sample(Scd4x *sensor)
{
    uint16_t words[3];
    if (!read_words(sensor, words, 3)) {
        return;
    }
    if (words[0] == 0) {
        restart(sensor, SCD4X_INVALID_SAMPLE);
        return;
    }

    uint32_t now = sensor->port.now_ms(sensor->port.context);
    sensor->reading = (Scd4xReading){
        .has_sample = true,
        .sampled_at_ms = now,
        .co2_ppm = words[0],
        .temperature_millic = ((21875 * (int32_t)words[1]) >> 13) - 45000,
        .humidity_millipct = (12500u * words[2]) >> 13,
        .fault = SCD4X_OK
    };
    sensor->ready_since_ms = now;
    schedule(sensor, SCD4X_POLL, MEASUREMENT_MS);
}

void scd4x_init(Scd4x *sensor, Scd4xPort port)
{
    *sensor = (Scd4x){ .port = port };
    restart(sensor, SCD4X_OK);
}

void scd4x_step(Scd4x *sensor)
{
    uint32_t now = sensor->port.now_ms(sensor->port.context);
    if (now - sensor->next_ms > UINT32_MAX / 2) {
        return;
    }

    switch (sensor->phase) {
    case SCD4X_POWER_OFF:
        sensor->port.power(sensor->port.context, true);
        schedule(sensor, SCD4X_BOOTING, BOOT_MS);
        break;
    case SCD4X_BOOTING:
        /* SCD4x can NACK wake-up. */
        if (send_command(sensor, WAKE_UP, true)) {
            schedule(sensor, SCD4X_WAKE_WAIT, WAKE_MS);
        }
        break;
    case SCD4X_WAKE_WAIT:
        /* Try stop even after an MCU-only reset, when the sensor may be running. */
        if (send_command(sensor, STOP_PERIODIC, true)) {
            schedule(sensor, SCD4X_STOP_WAIT, STOP_MS);
        }
        break;
    case SCD4X_STOP_WAIT:
        if (send_command(sensor, REINIT, false)) {
            schedule(sensor, SCD4X_REINIT_WAIT, REINIT_MS);
        }
        break;
    case SCD4X_REINIT_WAIT:
        if (send_command(sensor, START_PERIODIC, false)) {
            sensor->ready_since_ms = sensor->port.now_ms(sensor->port.context);
            schedule(sensor, SCD4X_POLL, MEASUREMENT_MS);
        }
        break;
    case SCD4X_POLL:
        if (send_command(sensor, GET_DATA_READY, false)) {
            schedule(sensor, SCD4X_READY_REPLY, RESPONSE_MS);
        }
        break;
    case SCD4X_READY_REPLY:
        read_ready(sensor);
        break;
    case SCD4X_SAMPLE_REPLY:
        read_sample(sensor);
        break;
    }
}
