#include "presence.h"

bool presence_step(Presence *presence, uint32_t now)
{
    if (now - presence->next_ms > UINT32_MAX / 2) {
        return false;
    }

    presence->next_ms = now + 100;
    uint16_t counts;
    presence->fault = !presence->read(&counts);
    if (presence->fault || (presence->high ? counts >= 1500 : counts < 1700)) {
        presence->consecutive = 0;
        return false;
    }

    if (++presence->consecutive < 2) {
        return false;
    }

    presence->consecutive = 0;
    presence->high = !presence->high;
    return presence->high;
}
