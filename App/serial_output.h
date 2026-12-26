#ifndef SERIAL_OUTPUT_H
#define SERIAL_OUTPUT_H

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    void *context;
    bool (*write)(void *context, const char *data, size_t length);
} SerialOutput;

#endif
