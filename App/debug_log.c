#include "debug_log.h"

#include <inttypes.h>
#include <stdio.h>

bool debug_log(SerialOutput output, uint32_t now_ms, DebugLevel level,
               const char *module, const char *message)
{
    char line[128];
    int length = snprintf(line, sizeof line, "D,%" PRIu32 ",%s,%s,%s\r\n",
                          now_ms, level == DEBUG_WARN ? "WARN" : "INFO",
                          module, message);
    return length > 0 && (size_t)length < sizeof line &&
           output.write(output.context, line, (size_t)length);
}
