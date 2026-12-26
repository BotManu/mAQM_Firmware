#ifndef DEBUG_LOG_H
#define DEBUG_LOG_H

#include "serial_output.h"

#include <stdint.h>

typedef enum {
    DEBUG_INFO,
    DEBUG_WARN
} DebugLevel;

bool debug_log(SerialOutput output, uint32_t now_ms, DebugLevel level,
               const char *module, const char *message);

#endif
