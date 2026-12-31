#include "panel.h"

static bool command(Panel *panel, uint8_t op, const uint8_t *data, size_t size)
{
    return panel->port.write(false, &op, 1) &&
           (!size || panel->port.write(true, data, size));
}

static bool initialize(Panel *panel)
{
    return command(panel, 0x01, (const uint8_t[]){3, 0, 0x2b, 0x2b}, 4) &&
           command(panel, 0x06, (const uint8_t[]){0x17, 0x17, 0x17}, 3) &&
           command(panel, 0x04, NULL, 0);
}

/* Waveform tables from the Waveshare prototype driver.
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documnetation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to  whom the Software is
# furished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in
# all copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS OR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
# THE SOFTWARE.
*/
static const unsigned char EPD_4IN2_lut_vcom0[] = {
    0x00, 0x08, 0x08, 0x00, 0x00, 0x02,
	0x00, 0x0F, 0x0F, 0x00, 0x00, 0x01,
	0x00, 0x08, 0x08, 0x00, 0x00, 0x02,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00,
	};
static const unsigned char EPD_4IN2_lut_ww[] = {
	0x50, 0x08, 0x08, 0x00, 0x00, 0x02,
	0x90, 0x0F, 0x0F, 0x00, 0x00, 0x01,
	0xA0, 0x08, 0x08, 0x00, 0x00, 0x02,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	};
static const unsigned char EPD_4IN2_lut_bw[] = {
	0x50, 0x08, 0x08, 0x00, 0x00, 0x02,
	0x90, 0x0F, 0x0F, 0x00, 0x00, 0x01,
	0xA0, 0x08, 0x08, 0x00, 0x00, 0x02,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	};
static const unsigned char EPD_4IN2_lut_wb[] = {
	0xA0, 0x08, 0x08, 0x00, 0x00, 0x02,
	0x90, 0x0F, 0x0F, 0x00, 0x00, 0x01,
	0x50, 0x08, 0x08, 0x00, 0x00, 0x02,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	};
static const unsigned char EPD_4IN2_lut_bb[] = {
	0x20, 0x08, 0x08, 0x00, 0x00, 0x02,
	0x90, 0x0F, 0x0F, 0x00, 0x00, 0x01,
	0x10, 0x08, 0x08, 0x00, 0x00, 0x02,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	};

static bool panel_load_full_lut(Panel *panel)
{
    return command(panel, 0x20, EPD_4IN2_lut_vcom0, 36) &&
           command(panel, 0x21, EPD_4IN2_lut_ww, 36) &&
           command(panel, 0x22, EPD_4IN2_lut_bw, 36) &&
           command(panel, 0x23, EPD_4IN2_lut_wb, 36) &&
           command(panel, 0x24, EPD_4IN2_lut_bb, 36);
}

static bool send_frame(Panel *panel)
{
    static const uint8_t black_row[PANEL_WIDTH / 8];
    if (!command(panel, 0x00, (const uint8_t[]){0xbf}, 1) ||
        !command(panel, 0x30, (const uint8_t[]){0x3c}, 1) ||
        !command(panel, 0x61, (const uint8_t[]){1, 0x90, 1, 0x2c}, 4) ||
        !command(panel, 0x82, (const uint8_t[]){0x12}, 1) ||
        !command(panel, 0x50, (const uint8_t[]){0x97}, 1) ||
        !panel_load_full_lut(panel) ||
        !command(panel, 0x10, NULL, 0)) {
        return false;
    }
    for (unsigned row = 0; row < PANEL_HEIGHT; ++row) {
        if (!panel->port.write(true, black_row, sizeof black_row)) {
            return false;
        }
    }
    return command(panel, 0x13, panel->frame, PANEL_BYTES) &&
           command(panel, 0x12, NULL, 0);
}

static void transition(Panel *panel, PanelPhase phase, uint32_t now, uint32_t wait)
{
    panel->phase = phase;
    panel->phase_ms = now;
    panel->next_ms = now + wait;
}

void panel_start(Panel *panel, uint32_t now, const uint8_t *frame)
{
    panel->frame = frame;
    panel->port.reset(false);
    transition(panel, PANEL_RESET_LOW, now, 10);
}

PanelResult panel_step(Panel *panel, uint32_t now)
{
    if (now - panel->next_ms > UINT32_MAX / 2) {
        return PANEL_PENDING;
    }

    switch (panel->phase) {
    case PANEL_IDLE:
        return PANEL_PENDING;
    case PANEL_RESET_LOW:
        panel->port.reset(true);
        transition(panel, PANEL_RESET_HIGH, now, 10);
        return PANEL_PENDING;
    case PANEL_RESET_HIGH:
        if (initialize(panel)) {
            transition(panel, PANEL_POWER_WAIT, now, 20);
            return PANEL_PENDING;
        }
        break;
    case PANEL_POWER_WAIT:
    case PANEL_REFRESH_WAIT:
    case PANEL_OFF_WAIT:
        if (now - panel->phase_ms >= 15000 || !command(panel, 0x71, NULL, 0)) {
            break;
        }
        if (panel->port.busy()) {
            panel->saw_busy = true;
            panel->next_ms = now + 20;
            return PANEL_PENDING;
        }
        if (panel->phase == PANEL_POWER_WAIT && send_frame(panel)) {
            panel->saw_busy = panel->port.busy();
            transition(panel, PANEL_REFRESH_WAIT, now, 20);
            return PANEL_PENDING;
        }
        if (panel->phase == PANEL_REFRESH_WAIT) {
            if (!panel->saw_busy && now - panel->phase_ms < 250) {
                panel->next_ms = now + 20;
                return PANEL_PENDING;
            }
            if (panel->saw_busy &&
                command(panel, 0x50, (const uint8_t[]){0xf7}, 1) &&
                command(panel, 0x02, NULL, 0)) {
                transition(panel, PANEL_OFF_WAIT, now, 20);
                return PANEL_PENDING;
            }
        }
        if (panel->phase == PANEL_OFF_WAIT &&
            command(panel, 0x07, (const uint8_t[]){0xa5}, 1)) {
            panel->phase = PANEL_IDLE;
            return PANEL_DONE;
        }
        break;
    }

    panel->port.reset(false);
    panel->phase = PANEL_IDLE;
    return PANEL_FAILED;
}
