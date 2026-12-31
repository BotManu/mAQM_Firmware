#include "display.h"
#include "fonts.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t framebuffer[PANEL_BYTES];

static void ink(unsigned x, unsigned y)
{
    if (x < PANEL_WIDTH && y < PANEL_HEIGHT) {
        framebuffer[y * (PANEL_WIDTH / 8) + x / 8] &= (uint8_t)~(0x80u >> (x % 8));
    }
}

static void rule(unsigned x, unsigned y, unsigned width, unsigned height)
{
    for (unsigned row = 0; row < height; ++row) {
        for (unsigned col = 0; col < width; ++col) {
            ink(x + col, y + row);
        }
    }
}

static void label(unsigned x, unsigned y, const char *text, const sFONT *font,
                  unsigned scale)
{
    unsigned stride = (font->Width + 7u) / 8u;
    for (; *text; ++text, x += font->Width * scale) {
        unsigned ch = (unsigned char)*text;
        if (ch < 32 || ch > 126) {
            ch = '?';
        }
        const uint8_t *glyph = font->table + (ch - 32) * stride * font->Height;
        for (unsigned row = 0; row < font->Height; ++row) {
            for (unsigned col = 0; col < font->Width; ++col) {
                if (glyph[row * stride + col / 8] & (0x80u >> (col % 8))) {
                    rule(x + col * scale, y + row * scale, scale, scale);
                }
            }
        }
    }
}

static void time_label(unsigned x, unsigned y, const char *prefix, uint32_t ms)
{
    char text[24];
    unsigned long seconds = ms / 1000u;
    snprintf(text, sizeof text, "%s%02lu:%02lu:%02lu", prefix, seconds / 3600,
             seconds / 60 % 60, seconds % 60);
    label(x, y, text, &Font16, 1);
}

static void render(uint32_t now, const StationSnapshot *co2, const ParticulateSnapshot *pm)
{
    char value[24];
    memset(framebuffer, 0xff, sizeof framebuffer);
    rule(24, 49, 352, 2);
    rule(24, 165, 352, 2);
    rule(24, 232, 352, 2);
    rule(199, 51, 2, 181);

    label(24, 25, "AIR QUALITY", &Font16, 1);
    time_label(244, 25, "UP ", now);
    label(24, 66, "CO2", &Font16, 1);
    label(218, 66, "PM2.5", &Font16, 1);

    strcpy(value, "-");
    if (co2->has_sample) {
        snprintf(value, sizeof value, "%u", (unsigned)co2->co2_ppm);
    }
    label(24, 91, value, &Font24, 2);
    label(24, 143, co2->stale && co2->has_sample ? "ppm  LAST" : "ppm", &Font16, 1);

    strcpy(value, "-");
    if (pm->has_sample) {
        unsigned tenths = pm->mass_tenths[1];
        snprintf(value, sizeof value, "%u.%u", tenths / 10, tenths % 10);
    }
    label(218, 91, value, &Font24, strlen(value) > 4 ? 1 : 2);
    label(218, 143, pm->stale && pm->has_sample ? "ug/m3  LAST" : "ug/m3", &Font16, 1);

    label(24, 178, "Temperature", &Font16, 1);
    label(218, 178, "Humidity", &Font16, 1);
    strcpy(value, "-");
    if (co2->has_sample) {
        int32_t mt = co2->temperature_millic;
        unsigned tenths = ((unsigned)labs((long)mt) + 50u) / 100u;
        snprintf(value, sizeof value, "%s%u.%u C", mt < 0 ? "-" : "",
                 tenths / 10, tenths % 10);
    }
    label(24, 201, value, &Font24, 1);
    strcpy(value, "-");
    if (co2->has_sample) {
        snprintf(value, sizeof value, "%u %% RH",
                 (unsigned)((co2->humidity_millipct + 500u) / 1000u));
    }
    label(218, 201, value, &Font24, 1);

    if (co2->has_sample) {
        time_label(24, 248, "CO2 ", co2->sampled_at_ms);
    } else {
        label(24, 248, "CO2 pending", &Font16, 1);
    }
    if (pm->has_sample) {
        time_label(218, 248, "PM ", pm->sampled_at_ms);
    } else {
        label(218, 248, "PM pending", &Font16, 1);
    }
}

bool display_recent_motion(const Display *display, uint32_t now)
{
    return display->had_motion && now - display->motion_ms < 120000;
}

static bool changed(const Display *display, const StationSnapshot *co2,
                    const ParticulateSnapshot *pm)
{
    const StationSnapshot *old = &display->shown_co2;
    const ParticulateSnapshot *old_pm = &display->shown_pm;
    return co2->has_sample != old->has_sample || co2->stale != old->stale ||
           pm->has_sample != old_pm->has_sample || pm->stale != old_pm->stale ||
           (pm->has_sample && pm->sampled_at_ms != old_pm->sampled_at_ms) ||
           (co2->has_sample &&
            (abs((int)co2->co2_ppm - (int)old->co2_ppm) >= 50 ||
             labs((long)co2->temperature_millic - old->temperature_millic) >= 300 ||
             labs((long)co2->humidity_millipct - (long)old->humidity_millipct) >= 2000));
}

DisplayResult display_step(Display *display, uint32_t now, bool motion,
                            const StationSnapshot *co2, const ParticulateSnapshot *pm,
                            bool pm_pending)
{
    if (motion) {
        if (!display_recent_motion(display, now)) {
            display->visit_refreshes = 0;
        }
        display->had_motion = true;
        display->motion_ms = now;
    }

    if (display->panel.phase != PANEL_IDLE) {
        PanelResult result = panel_step(&display->panel, now);
        if (result == PANEL_DONE) return DISPLAY_DONE;
        if (result == PANEL_FAILED) return DISPLAY_FAILED;
        return DISPLAY_IDLE;
    }

    if (!display_recent_motion(display, now) || display->visit_refreshes >= 2 ||
        (display->visit_refreshes != 0 &&
         (now - display->last_refresh_ms < 30000 || !changed(display, co2, pm) ||
          (pm_pending && !pm->has_sample && now - display->last_refresh_ms < 90000)))) {
        return DISPLAY_IDLE;
    }

    render(now, co2, pm);
    display->shown_co2 = *co2;
    display->shown_pm = *pm;
    display->last_refresh_ms = now;
    display->visit_refreshes++;
    panel_start(&display->panel, now, framebuffer);
    return DISPLAY_STARTED;
}
