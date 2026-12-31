#ifndef PRESENCE_H
#define PRESENCE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool (*read)(uint16_t *counts);
    uint32_t next_ms;
    unsigned consecutive;
    bool high;
    bool fault;
} Presence;

bool presence_step(Presence *presence, uint32_t now);

#endif
