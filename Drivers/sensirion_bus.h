#ifndef SENSIRION_BUS_H
#define SENSIRION_BUS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SENSOR_OK,
    SENSOR_NACK,
    SENSOR_BUS_LOW,
    SENSOR_IO_ERROR,
    SENSOR_CRC_ERROR,
    SENSOR_INVALID_SAMPLE,
    SENSOR_READY_TIMEOUT
} SensorFault;

typedef struct {
    void *context;
    uint32_t (*now_ms)(void *context);
    SensorFault (*write)(void *context, uint8_t address, const uint8_t *data,
                         size_t length);
    SensorFault (*read)(void *context, uint8_t address, uint8_t *data,
                        size_t length);
} SensirionBus;

SensorFault sensirion_command(SensirionBus bus, uint8_t address, uint16_t command);
SensorFault sensirion_read_words(SensirionBus bus, uint8_t address,
                                 uint16_t *words, size_t count);

#endif
