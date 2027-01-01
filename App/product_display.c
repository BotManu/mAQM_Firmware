#include "product_display.h"
#include "fonts.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t frame[PANEL_BYTES], previous[PANEL_BYTES];

static void rectangle(unsigned x, unsigned y, unsigned width, unsigned height)
{
    for (unsigned row = y; row < y + height && row < PANEL_HEIGHT; ++row) {
        for (unsigned col = x; col < x + width && col < PANEL_WIDTH; ++col) {
            frame[row * (PANEL_WIDTH / 8) + col / 8] &= (uint8_t)~(0x80u >> (col % 8));
        }
    }
}

static void text(unsigned x, unsigned y, const char *value, const sFONT *font, unsigned zoom)
{
    unsigned stride = (font->Width + 7u) / 8u;
    for (; *value && x < PANEL_WIDTH; ++value, x += font->Width * zoom) {
        unsigned ch = (unsigned char)*value;
        if (ch < 32 || ch > 126) ch = '?';
        const uint8_t *glyph = font->table + (ch - 32) * stride * font->Height;
        for (unsigned row = 0; row < font->Height; ++row) {
            for (unsigned col = 0; col < font->Width; ++col) {
                if (glyph[row * stride + col / 8] & (0x80u >> (col % 8))) {
                    rectangle(x + col * zoom, y + row * zoom, zoom, zoom);
                }
            }
        }
    }
}

static unsigned battery_percent(uint16_t mv)
{
    if (mv <= 3300) return 0;
    if (mv >= 4200) return 100;
    return (mv - 3300u) / 9u;
}

static void battery_icon(uint16_t mv)
{
    rectangle(328, 25, 44, 2);
    rectangle(328, 45, 44, 2);
    rectangle(328, 25, 2, 22);
    rectangle(370, 25, 2, 22);
    rectangle(372, 31, 4, 10);
    if (mv) rectangle(332, 29, 36 * battery_percent(mv) / 100u, 14);
    else text(342, 28, "?", &Font16, 1);
}

static void metric(unsigned x, unsigned y, const char *label, const char *value, unsigned zoom)
{
    text(x, y, label, &Font16, 1);
    text(x, y + 23, value, &Font24, zoom);
}

static void radio_view(const ProductView *view)
{
    text(24, 25, "LoRaWAN", &Font16, 1);
    text(24, 73, view->radio_status, &Font16, 1);
    const char *line = view->radio_id;
    for (unsigned y = 110; *line && y < 224; y += 30) {
        char row[36];
        size_t length = strcspn(line, "\n");
        size_t visible = length < sizeof row - 1 ? length : sizeof row - 1;
        memcpy(row, line, visible);
        row[visible] = 0;
        text(24, y, row, &Font16, 1);
        line += length + (line[length] == '\n');
    }
    text(24, 252, "Double press to pair", &Font16, 1);
}

static void render(const ProductView *view)
{
    memset(frame, 0xff, sizeof frame);
    rectangle(24, 55, 352, 2);
    rectangle(24, 233, 352, 2);
    battery_icon(view->battery_mv);
    if (view->radio_details) {
        radio_view(view);
        return;
    }

    char co2[20] = "-", pm[20] = "-", temp[20] = "-", rh[20] = "-", battery[32] = "-";
    if (view->air.has_sample) snprintf(co2, sizeof co2, "%u", view->air.co2_ppm);
    if (view->pm.has_sample) {
        unsigned p = view->pm.mass_tenths[1];
        snprintf(pm, sizeof pm, "%u.%u", p / 10, p % 10);
    }
    if (view->hdc_valid) {
        long mt = view->air.temperature_millic;
        unsigned tenth = (labs(mt) + 50u) / 100u;
        snprintf(temp, sizeof temp, "%s%u.%u C", mt < 0 ? "-" : "", tenth / 10, tenth % 10);
        snprintf(rh, sizeof rh, "%lu %%", (unsigned long)(view->air.humidity_millipct + 500u) / 1000u);
    }
    if (view->battery_mv) {
        snprintf(battery, sizeof battery, "%u.%03u V   %u%%",
                 view->battery_mv / 1000, view->battery_mv % 1000, battery_percent(view->battery_mv));
    }
    const char *co2_label = view->air.stale ? "CO2 ppm (last)" : "CO2 ppm";
    const char *pm_label = view->pm.stale ? "PM2.5 (last)" : "PM2.5 ug/m3";

    switch (view->screen) {
    case 0:
        text(24, 25, "CO2 / TEMPERATURE", &Font16, 1);
        metric(24, 80, co2_label, co2, 2);
        metric(212, 80, "Temperature", temp, 1);
        text(24, 252, pm_label, &Font16, 1);
        text(200, 252, pm, &Font16, 1);
        break;
    case 1:
        text(24, 25, "CO2 / PARTICULATES", &Font16, 1);
        metric(24, 80, co2_label, co2, 2);
        metric(212, 80, pm_label, pm, strlen(pm) > 4 ? 1 : 2);
        text(24, 252, "Temperature", &Font16, 1);
        text(200, 252, temp, &Font16, 1);
        break;
    case 2:
        text(24, 25, "TEMP / HUMIDITY", &Font16, 1);
        metric(24, 80, "Temperature", temp, 1);
        metric(212, 80, "Humidity", rh, 2);
        text(24, 252, "Battery", &Font16, 1);
        text(132, 252, battery, &Font16, 1);
        break;
    default:
        text(24, 25, "TEMPERATURE / TIME", &Font16, 1);
        metric(24, 80, "Temperature", temp, 1);
        metric(212, 80, view->date, view->time, 2);
        text(24, 252, co2_label, &Font16, 1);
        text(200, 252, co2, &Font16, 1);
        break;
    }
}

void product_display_start(ProductDisplay *display, uint32_t now, const ProductView *view)
{
    render(view);
    if (view->inverted) {
        for (size_t i = 0; i < sizeof frame; ++i) frame[i] ^= 0xffu;
    }
    panel_start_partial(&display->panel, now, frame,
                        display->previous_valid && display->partials < 5 ? previous : NULL);
}

PanelResult product_display_step(ProductDisplay *display, uint32_t now)
{
    PanelResult result = panel_step(&display->panel, now);
    if (result == PANEL_DONE) {
        display->partials = display->panel.previous ? display->partials + 1 : 0;
        memcpy(previous, frame, sizeof previous);
        display->previous_valid = true;
    } else if (result == PANEL_FAILED) {
        display->previous_valid = false;
    }
    return result;
}
