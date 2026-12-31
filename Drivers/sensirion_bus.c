#include "sensirion_bus.h"

SensorFault sensirion_command(SensirionBus bus, uint8_t address, uint16_t command)
{
    const uint8_t bytes[] = { (uint8_t)(command >> 8), (uint8_t)command };
    return bus.write(bus.context, address, bytes, sizeof bytes);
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

SensorFault sensirion_read_words(SensirionBus bus, uint8_t address,
                                 uint16_t *words, size_t count)
{
    uint8_t bytes[24];
    if (count > sizeof bytes / 3) {
        return SENSOR_IO_ERROR;
    }
    SensorFault fault = bus.read(bus.context, address, bytes, count * 3);
    if (fault != SENSOR_OK) {
        return fault;
    }

    for (size_t i = 0; i < count; ++i) {
        const uint8_t *word = &bytes[i * 3];
        if (word_crc(word) != word[2]) {
            return SENSOR_CRC_ERROR;
        }
        words[i] = (uint16_t)((uint16_t)word[0] << 8 | word[1]);
    }
    return SENSOR_OK;
}
