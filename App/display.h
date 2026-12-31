#ifndef DISPLAY_H
#define DISPLAY_H

#include "panel.h"
#include "station_snapshot.h"

typedef struct {
    Panel panel;
    StationSnapshot shown_co2;
    ParticulateSnapshot shown_pm;
    uint32_t last_refresh_ms;
    uint32_t motion_ms;
    unsigned visit_refreshes;
    bool had_motion;
} Display;

typedef enum { DISPLAY_IDLE, DISPLAY_STARTED, DISPLAY_DONE, DISPLAY_FAILED } DisplayResult;

DisplayResult display_step(Display *display, uint32_t now, bool motion,
                            const StationSnapshot *co2, const ParticulateSnapshot *pm,
                            bool pm_pending);
bool display_recent_motion(const Display *display, uint32_t now);

#endif
