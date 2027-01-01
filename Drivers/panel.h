#ifndef PANEL_H
#define PANEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { PANEL_WIDTH = 400, PANEL_HEIGHT = 300, PANEL_BYTES = 15000 };

typedef struct {
    bool (*write)(bool data, const uint8_t *bytes, size_t length);
    void (*reset)(bool released);
    bool (*busy)(void);
    void (*power)(bool on);
} PanelPort;

typedef enum {
    PANEL_IDLE, PANEL_SUPPLY_WAIT, PANEL_RESET_LOW, PANEL_RESET_HIGH, PANEL_POWER_WAIT,
    PANEL_REFRESH_WAIT, PANEL_OFF_WAIT
} PanelPhase;

typedef enum { PANEL_PENDING, PANEL_DONE, PANEL_FAILED } PanelResult;

typedef struct {
    PanelPort port;
    const uint8_t *frame;
    const uint8_t *previous;
    PanelPhase phase;
    uint32_t next_ms;
    uint32_t phase_ms;
    bool saw_busy;
} Panel;

void panel_start(Panel *panel, uint32_t now, const uint8_t *frame);
void panel_start_partial(Panel *panel, uint32_t now, const uint8_t *frame,
                         const uint8_t *previous);
PanelResult panel_step(Panel *panel, uint32_t now);

#endif
