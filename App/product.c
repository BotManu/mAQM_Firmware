#include "product.h"
#include "board.h"
#include "debug_log.h"
#include "product_display.h"
#include "product_flash.h"
#include "product_radio.h"
#include "stm32f4xx_hal.h"
#include "telemetry.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    CO2 = 0x62, PM = 0x69, HDC = 0x44, LIGHT = 0x39,
    SAMPLE_COUNT = 12, SAMPLE_MS = 5000, WARMUP_MS = 60000,
    MIN_BATCH_MS = 240000, MAX_BATCH_MS = 1200000, INACTIVITY_MS = 900000,
    DISPLAY_MS = 1800000, RADIO_MONTH_MIN = 30 * 1440,
    LED_PERIOD_MS = 15000, LED_BURST_MS = 500,
    CO2_INDICATOR_PPM = 1000, PM25_INDICATOR_TENTHS = 250, PM10_INDICATOR_TENTHS = 450
};

typedef enum {
    BATCH_IDLE, BATCH_BOOST, BATCH_BOOT, BATCH_CO2_STOP, BATCH_CO2_REINIT,
    BATCH_START, BATCH_SAMPLE, BATCH_POWER_OFF
} BatchPhase;
typedef enum { BUTTON_NONE, BUTTON_SHORT, BUTTON_DOUBLE, BUTTON_LONG } ButtonAction;

typedef struct {
    bool raw, pressed, long_sent, single_pending;
    uint32_t changed, down_at, released_at;
} Button;

typedef struct {
    BatchPhase phase;
    uint32_t started, next;
    unsigned slots, co2_count, pm_count, hdc_count;
    uint32_t co2, pm[4], humidity;
    int32_t temperature;
    bool co2_running, pm_running;
    SensorFault co2_fault, pm_fault;
} Batch;

typedef struct {
    SensirionBus bus;
    SerialOutput serial;
    ProductSettings settings;
    ProductView view;
    ProductDisplay display;
    ProductRadio radio;
    Batch batch;
    Button button;
    uint32_t last_activity, last_display, display_retry_at, light_at, light_candidate_at,
             pir_at, led_at, radio_retry_at, persist_at, last_saved_interval, displayed_minute,
             radio_last_check_ms;
    bool active, pir_armed, dark, light_candidate, light_pending, display_dirty, flash_ready,
         settings_dirty, batched, retry_batch, radio_checked_this_boot, display_backoff,
         radio_backoff;
    size_t console_length;
    char console_line[48];
} Product;

static bool due(uint32_t now, uint32_t deadline) { return (int32_t)(now - deadline) >= 0; }

static void log_event(Product *product, DebugLevel level, const char *module, const char *message)
{
    debug_log(product->serial, board_now_ms(NULL), level, module, message);
}

static SensorFault send(Product *product, uint8_t address, uint16_t command)
{
    return sensirion_command(product->bus, address, command);
}

static SensorFault read_words(Product *product, uint8_t address, uint16_t command,
                              uint16_t *words, size_t count)
{
    SensorFault result = send(product, address, command);
    if (result != SENSOR_OK) return result;
    HAL_Delay(address == PM ? 20 : 2);
    return sensirion_read_words(product->bus, address, words, count);
}

static SensorFault read_ready_sample(Product *product, uint8_t address, uint16_t ready_command,
                                     uint16_t sample_command, uint16_t mask,
                                     uint16_t *words, size_t count)
{
    uint16_t ready;
    SensorFault result = read_words(product, address, ready_command, &ready, 1);
    if (result != SENSOR_OK) return result;
    if (!(ready & mask)) return SENSOR_READY_TIMEOUT;
    return read_words(product, address, sample_command, words, count);
}

static SensorFault product_aux_sensor_read(void *context, uint8_t address, uint8_t *bytes,
                                           size_t size)
{
    (void)context;
    return board_aux_read(address, bytes, size) ? SENSOR_OK : SENSOR_IO_ERROR;
}

static uint32_t next_interval(const Product *product, uint16_t co2, unsigned pm,
                              int32_t temp, uint32_t humidity)
{
    const ProductView *view = &product->view;
    bool changed = (view->air.has_sample && abs((int)co2 - view->air.co2_ppm) >= 75) ||
                   (view->pm.has_sample && abs((int)pm - view->pm.mass_tenths[1]) >= 50) ||
                   (view->hdc_valid && (labs((long)temp - view->air.temperature_millic) >= 500 ||
                    labs((long)humidity - (long)view->air.humidity_millipct) >= 3000));
    uint32_t interval = product->settings.interval_ms;
    if (changed) return interval > MIN_BATCH_MS * 2u ? interval / 2u : MIN_BATCH_MS;
    return interval >= MAX_BATCH_MS - 120000u ? MAX_BATCH_MS : interval + 120000u;
}

static void publish_batch(Product *product, uint32_t now)
{
    Batch *batch = &product->batch;
    ProductView *view = &product->view;
    bool co2_ok = batch->co2_count >= 8, pm_ok = batch->pm_count >= 8;
    bool hdc_ok = batch->hdc_count >= 8;
    product->retry_batch = !(co2_ok && pm_ok && hdc_ok);
    if (co2_ok && pm_ok && hdc_ok && product->batched) {
        product->settings.interval_ms = next_interval(product, batch->co2 / batch->co2_count,
            batch->pm[1] / batch->pm_count, batch->temperature / (int32_t)batch->hdc_count,
            batch->humidity / batch->hdc_count);
    }
    bool first_batch = !product->batched;
    product->batched = true;
    view->air.stale = view->air.has_sample && !co2_ok;
    view->pm.stale = view->pm.has_sample && !pm_ok;
    if (co2_ok) {
        view->air.has_sample = true;
        view->air.sampled_at_ms = now;
        view->air.co2_ppm = batch->co2 / batch->co2_count;
    }
    if (pm_ok) {
        view->pm.has_sample = true;
        view->pm.sampled_at_ms = now;
        for (unsigned index = 0; index < 4; ++index) {
            view->pm.mass_tenths[index] = batch->pm[index] / batch->pm_count;
        }
    }
    view->hdc_valid = hdc_ok;
    view->air.temperature_millic = hdc_ok ? batch->temperature / (int32_t)batch->hdc_count : 0;
    view->air.humidity_millipct = hdc_ok ? batch->humidity / batch->hdc_count : 0;
    view->battery_mv = board_battery_mv();
    if (product->active || first_batch) product->display_dirty = true;
    char message[96];
    snprintf(message, sizeof message, "valid CO2/PM/HDC=%u/%u/%u interval=%lus battery=%umV faults=%u/%u",
             batch->co2_count, batch->pm_count, batch->hdc_count,
             (unsigned long)(product->retry_batch ? MIN_BATCH_MS :
                             product->settings.interval_ms) / 1000u, view->battery_mv,
             batch->co2_fault, batch->pm_fault);
    log_event(product, co2_ok && pm_ok && hdc_ok ? DEBUG_INFO : DEBUG_WARN, "batch", message);
    telemetry_publish_product(product->serial, &view->air, view->hdc_valid, now);
    telemetry_publish_particulate(product->serial, &view->pm, now);
    telemetry_publish_hdc(product->serial, &view->air, view->hdc_valid, now);
    batch->phase = BATCH_IDLE;
}

static void sample_slot(Product *product)
{
    Batch *batch = &product->batch;
    uint16_t words[8];
    bool hdc_started = board_aux_write(HDC, (const uint8_t[]){0x24, 0x00}, 2);
    uint32_t hdc_at = board_now_ms(NULL);
    if (batch->co2_running) {
        batch->co2_fault = read_ready_sample(product, CO2, 0xe4b8, 0xec05, 0x7ff, words, 3);
        if (batch->co2_fault == SENSOR_OK) {
            if (words[0]) {
                batch->co2 += words[0];
                batch->co2_count++;
            } else {
                batch->co2_fault = SENSOR_INVALID_SAMPLE;
            }
        }
    }
    if (batch->pm_running) {
        batch->pm_fault = read_ready_sample(product, PM, 0x0202, 0x03c4, 1, words, 8);
        if (batch->pm_fault == SENSOR_OK) {
            if (words[0] != UINT16_MAX && words[1] != UINT16_MAX &&
                words[2] != UINT16_MAX && words[3] != UINT16_MAX) {
                for (unsigned i = 0; i < 4; ++i) batch->pm[i] += words[i];
                batch->pm_count++;
            } else {
                batch->pm_fault = SENSOR_INVALID_SAMPLE;
            }
        }
    }
    uint32_t elapsed = board_now_ms(NULL) - hdc_at;
    if (hdc_started && elapsed < 20) HAL_Delay(20 - elapsed);
    if (hdc_started && sensirion_read_words((SensirionBus){
        .read = product_aux_sensor_read }, HDC, words, 2) == SENSOR_OK) {
        batch->temperature += (int32_t)(175000ull * words[0] / 65535u) - 45000;
        batch->humidity += 100000ull * words[1] / 65535u;
        batch->hdc_count++;
    }
}

static void batch_step(Product *product, uint32_t now)
{
    Batch *batch = &product->batch;
    if (batch->phase != BATCH_IDLE && !due(now, batch->next)) return;
    switch (batch->phase) {
    case BATCH_IDLE: {
        if (!product->batched && !due(now, batch->next)) return;
        uint32_t interval = product->retry_batch ? MIN_BATCH_MS : product->settings.interval_ms;
        if (product->active && interval > 600000u) interval = 600000u;
        if (product->batched && now - batch->started < interval) return;
        *batch = (Batch){ .phase = BATCH_BOOST, .started = now, .next = now + 1000 };
        board_sensor_power(true);
        log_event(product, DEBUG_INFO, "batch", "sensor boost on");
        break;
    }
    case BATCH_BOOST:
        board_co2_power_on();
        batch->phase = BATCH_BOOT;
        batch->next = now + 5000;
        break;
    case BATCH_BOOT:
        if (!board_sensor_bus_recover()) {
            log_event(product, DEBUG_WARN, "i2c2", "bus unavailable after sensor power up");
        }
        send(product, PM, 0xd304);
        /* SCD4x wake may NACK. Stop measurement even after an MCU-only reset. */
        send(product, CO2, 0x36f6);
        batch->phase = BATCH_CO2_STOP;
        batch->next = board_now_ms(NULL) + 25;
        break;
    case BATCH_CO2_STOP:
        send(product, CO2, 0x3f86);
        batch->phase = BATCH_CO2_REINIT;
        batch->next = board_now_ms(NULL) + 500;
        break;
    case BATCH_CO2_REINIT:
        send(product, CO2, 0x3646);
        batch->phase = BATCH_START;
        batch->next = board_now_ms(NULL) + 25;
        break;
    case BATCH_START: {
        batch->co2_fault = send(product, CO2, 0x21b1);
        batch->pm_fault = send(product, PM, 0x0021);
        batch->co2_running = batch->co2_fault == SENSOR_OK;
        batch->pm_running = batch->pm_fault == SENSOR_OK;
        batch->phase = BATCH_SAMPLE;
        batch->next = board_now_ms(NULL) + WARMUP_MS + 250;
        char message[48];
        snprintf(message, sizeof message, "60-second warm-up, start status CO2/PM=%u/%u",
                 batch->co2_fault, batch->pm_fault);
        log_event(product, batch->co2_running && batch->pm_running ? DEBUG_INFO : DEBUG_WARN,
                  "batch", message);
        break;
    }
    case BATCH_SAMPLE:
        sample_slot(product);
        if (++batch->slots == SAMPLE_COUNT) {
            if (batch->pm_running) send(product, PM, 0x0104);
            if (batch->co2_running) send(product, CO2, 0x3f86);
            batch->phase = BATCH_POWER_OFF;
            batch->next = board_now_ms(NULL) + 500;
        } else {
            batch->next += SAMPLE_MS;
        }
        break;
    case BATCH_POWER_OFF:
        board_sensor_power(false);
        log_event(product, DEBUG_INFO, "batch", "sensor rails off");
        publish_batch(product, board_now_ms(NULL));
        break;
    }
}

static ButtonAction button_step(Button *button, bool raw, uint32_t now)
{
    if (raw != button->raw) {
        button->raw = raw;
        button->changed = now;
    }
    if (raw != button->pressed && now - button->changed >= 25) {
        button->pressed = raw;
        if (raw) {
            button->down_at = now;
            button->long_sent = false;
        } else if (!button->long_sent) {
            if (button->single_pending) {
                button->single_pending = false;
                return BUTTON_DOUBLE;
            }
            button->single_pending = true;
            button->released_at = now;
        }
    }
    if (button->pressed && !button->long_sent && now - button->down_at > 2000) {
        button->long_sent = true;
        button->single_pending = false;
        return BUTTON_LONG;
    }
    if (button->single_pending && !button->raw && now - button->released_at >= 350) {
        button->single_pending = false;
        return BUTTON_SHORT;
    }
    return BUTTON_NONE;
}

static void activity(Product *product, uint32_t now)
{
    if (!product->active) product->display_dirty = true;
    product->active = true;
    product->last_activity = now;
}

static void apply_button(Product *product, ButtonAction action, uint32_t now)
{
    if (action == BUTTON_NONE) return;
    activity(product, now);
    product->display_dirty = true;
    switch (action) {
    case BUTTON_SHORT:
        log_event(product, DEBUG_INFO, "button", "short");
        if (product->view.radio_details) product->view.radio_details = false;
        else product->view.screen = (product->view.screen + 1u) % 4;
        break;
    case BUTTON_DOUBLE:
        log_event(product, DEBUG_INFO, "button", "double");
        if (product->view.radio_details) {
            if (product->radio.phase == RADIO_SLEEP) {
                product_radio_request(&product->radio, now, true, false);
                product->view.radio_status = "Searching for network";
            }
        } else {
            product->view.radio_details = true;
            product->view.radio_status = product->settings.radio_id[0] ? "Cached identity" : "Reading identity";
            if (!product->settings.radio_id[0]) product_radio_request(&product->radio, now, false, false);
        }
        break;
    case BUTTON_LONG:
        log_event(product, DEBUG_INFO, "button", "long");
        product->settings.inversion = (product->settings.inversion + 1u) % 3;
        if (product->settings.inversion == 2 && !product->light_pending) product->light_at = now;
        product->view.radio_details = false;
        product->settings_dirty = true;
        break;
    case BUTTON_NONE:
        break;
    }
}

static void presence_step(Product *product, uint32_t now)
{
    if (product->active && now - product->last_activity >= INACTIVITY_MS) product->active = false;
    bool interrupt = board_pir_interrupt();
    if (!interrupt && !due(now, product->pir_at)) return;
    product->pir_at = now + 200;
    uint16_t counts = 0;
    bool valid = !interrupt && board_pir_read(&counts);
    if (interrupt || (valid && counts >= 1700)) {
        if (product->pir_armed) {
            product->pir_armed = false;
            activity(product, now);
            log_event(product, DEBUG_INFO, "pir", "motion");
        }
    } else if (valid && counts < 1500) {
        product->pir_armed = true;
    }
}

static void light_step(Product *product, uint32_t now)
{
    if (due(now, product->light_at)) {
        if (product->light_pending) {
            uint8_t bytes[4];
            bool valid = board_aux_reg(LIGHT, 0xb4, bytes, sizeof bytes);
            board_aux_write(LIGHT, (const uint8_t[]){0x80, 0}, 2);
            product->light_pending = false;
            product->light_at = now + 5000;
            if (valid) {
                unsigned counts = bytes[0] | (unsigned)bytes[1] << 8;
                bool dark = product->dark ? counts < 40 : counts < 20;
                if (dark != product->light_candidate) {
                    product->light_candidate = dark;
                    product->light_candidate_at = now;
                } else if (now - product->light_candidate_at >= 15000) {
                    product->dark = dark;
                }
            }
        } else if (product->settings.inversion == 2) {
            product->light_pending = board_aux_write(LIGHT, (const uint8_t[]){0x80, 1}, 2) &&
                board_aux_write(LIGHT, (const uint8_t[]){0x81, 0xf6}, 2) &&
                board_aux_write(LIGHT, (const uint8_t[]){0x80, 3}, 2);
            if (!product->light_pending) board_aux_write(LIGHT, (const uint8_t[]){0x80, 0}, 2);
            product->light_at = now + (product->light_pending ? 40 : 5000);
        }
    }
    bool inverted = product->settings.inversion == 1 ||
                    (product->settings.inversion == 2 && product->dark);
    if (inverted != product->view.inverted) {
        product->view.inverted = inverted;
        product->display_dirty = true;
    }
}

static void display_step(Product *product, uint32_t now)
{
    if (product->display.panel.phase != PANEL_IDLE) {
        PanelResult result = product_display_step(&product->display, now);
        if (result == PANEL_DONE) {
            product->last_display = now;
            log_event(product, DEBUG_INFO, "display", "refresh complete");
        } else if (result == PANEL_FAILED) {
            product->display_dirty = true;
            product->display_retry_at = now + 30000;
            product->display_backoff = true;
            log_event(product, DEBUG_WARN, "display", "panel transfer or BUSY failed");
        }
        return;
    }
    uint32_t minute = board_calendar_minutes(product->view.date, product->view.time);
    if (product->active && product->view.screen == 3 && !product->view.radio_details &&
        minute != product->displayed_minute) product->display_dirty = true;
    if (product->display_backoff && due(now, product->display_retry_at)) product->display_backoff = false;
    if (product->display_backoff ||
        (!product->display_dirty && now - product->last_display < DISPLAY_MS)) return;
    product->displayed_minute = minute;
    product->display_dirty = false;
    product_display_start(&product->display, now, &product->view);
    log_event(product, DEBUG_INFO, "display",
              product->display.panel.previous ? "partial refresh" : "full refresh");
}

static bool indicators_step(Product *product, uint32_t now)
{
    uint32_t elapsed = now - product->led_at;
    if (elapsed >= LED_PERIOD_MS) {
        product->led_at += elapsed / LED_PERIOD_MS * LED_PERIOD_MS;
        elapsed %= LED_PERIOD_MS;
    }
    bool co2_valid = product->view.air.has_sample && !product->view.air.stale;
    bool pm_valid = product->view.pm.has_sample && !product->view.pm.stale;
    bool above = (co2_valid && product->view.air.co2_ppm > CO2_INDICATOR_PPM) ||
                 (pm_valid && (product->view.pm.mass_tenths[1] > PM25_INDICATOR_TENTHS ||
                               product->view.pm.mass_tenths[3] > PM10_INDICATOR_TENTHS));
    bool burst = elapsed < LED_BURST_MS;
    board_indicators(burst && co2_valid && pm_valid && !above, burst && above);
    return burst || elapsed >= LED_PERIOD_MS - 1000u;
}

static void radio_step(Product *product, uint32_t now)
{
    ProductView *view = &product->view;
    char date[11], time[6];
    uint32_t minute = board_calendar_minutes(date, time);
    RadioResult result = product_radio_step(&product->radio, now, &product->settings);
    if (result == RADIO_ID_READ) {
        product->settings.radio_checked_minute = minute;
        product->radio_last_check_ms = now;
        product->radio_checked_this_boot = true;
        product->settings_dirty = true;
        view->radio_status = "Cached identity";
    } else if (result == RADIO_JOINED) {
        view->radio_status = product->radio.joined_status[0] ? product->radio.joined_status : "Network joined";
    } else if (result == RADIO_JOIN_FAILED) {
        view->radio_status = "No network joined";
    } else if (result == RADIO_ID_FAILED) {
        view->radio_status = "Radio unavailable";
    }
    if (result != RADIO_NO_RESULT) {
        if (result == RADIO_SLEEP_FAILED) log_event(product, DEBUG_WARN, "radio", "sleep unconfirmed");
        else {
            log_event(product, DEBUG_INFO, "radio", view->radio_status);
            if (view->radio_details) product->display_dirty = true;
        }
        product->radio_retry_at = now + 3600000;
        product->radio_backoff = true;
    }
    if (product->radio_backoff && due(now, product->radio_retry_at)) product->radio_backoff = false;
    uint32_t checked = product->settings.radio_checked_minute;
    bool check_due = minute ? checked && minute >= checked && minute - checked >= RADIO_MONTH_MIN :
                     now - product->radio_last_check_ms >= (uint32_t)RADIO_MONTH_MIN * 60000u;
    if (!product->settings.radio_id[0] || check_due ||
        (minute && !checked && !product->radio_checked_this_boot)) {
        if (!product->radio_backoff && product->radio.phase == RADIO_SLEEP) {
            product_radio_request(&product->radio, now, false, false);
        }
    }
    if (minute && !checked && product->radio_checked_this_boot) {
        product->settings.radio_checked_minute = minute;
        product->settings_dirty = true;
    }
}

static void console_step(Product *product)
{
    uint8_t byte;
    while (board_console_byte(&byte)) {
        if (byte == '\r' || byte == '\n') {
            if (!product->console_length) continue;
            product->console_line[product->console_length] = 0;
            char timestamp[20];
            if (strcmp(product->console_line, "TIME?") == 0) {
                bool valid = board_rtc_read(timestamp);
                log_event(product, valid ? DEBUG_INFO : DEBUG_WARN, "rtc",
                          valid ? timestamp : "clock unavailable");
            } else {
                unsigned y, m, d, h, min, sec = 0;
                char extra;
                bool parsed = sscanf(product->console_line, "TIME %4u-%2u-%2u %2u:%2u:%2u%c",
                                     &y, &m, &d, &h, &min, &sec, &extra) == 6;
                if (!parsed) {
                    parsed = sscanf(product->console_line, "TIME %4u-%2u-%2u %2u:%2u%c",
                                    &y, &m, &d, &h, &min, &extra) == 5;
                }
                bool valid = parsed && board_rtc_set(y, m, d, h, min, sec) &&
                             board_rtc_read(timestamp);
                log_event(product, valid ? DEBUG_INFO : DEBUG_WARN, "rtc",
                          valid ? timestamp : parsed ? "RTC rejected date or time" :
                          "expected TIME YYYY-MM-DD HH:MM:SS");
                if (valid) product->display_dirty = true;
            }
            product->console_length = 0;
        } else if (product->console_length < sizeof product->console_line - 1) {
            product->console_line[product->console_length++] = (char)byte;
        }
    }
}

void product_run(void)
{
    Product product = { .serial = board_serial_output(), .bus = board_sensor_bus(),
                        .settings.interval_ms = MAX_BATCH_MS, .display_dirty = true,
                        .pir_armed = true, .view.radio_status = "Radio idle" };
    bool rtc = board_product_init();
    product.display.panel.port = board_panel_port();
    log_event(&product, DEBUG_INFO, "product", "V2 boot");
    if (!rtc) log_event(&product, DEBUG_WARN, "rtc", "wake timer unavailable");
    product.flash_ready = product_flash_load(&product.settings);
    if (!product.flash_ready) log_event(&product, DEBUG_WARN, "flash", "W25Q16 unavailable");
    if (product.settings.interval_ms < MIN_BATCH_MS || product.settings.interval_ms > MAX_BATCH_MS) {
        product.settings.interval_ms = MAX_BATCH_MS;
    }
    product.last_saved_interval = product.settings.interval_ms;
    uint32_t now = board_now_ms(NULL);
    product.batch.next = now + 1000;
    product.led_at = now;
    product.persist_at = now + 3600000;
    product.view.radio_id = product.settings.radio_id;
    product.view.battery_mv = board_battery_mv();
    product_radio_request(&product.radio, now, false, product.settings.radio_id[0] != 0);
    for (;;) {
        now = board_now_ms(NULL);
        console_step(&product);
        presence_step(&product, now);
        apply_button(&product, button_step(&product.button, board_button(), now), now);
        batch_step(&product, now);
        light_step(&product, now);
        radio_step(&product, now);
        display_step(&product, now);
        bool led_timing = indicators_step(&product, now);
        if (product.flash_ready && product.batch.phase == BATCH_IDLE &&
            (product.settings_dirty || (due(now, product.persist_at) &&
             product.settings.interval_ms != product.last_saved_interval))) {
            if (product_flash_save(&product.settings)) {
                product.last_saved_interval = product.settings.interval_ms;
            } else {
                log_event(&product, DEBUG_WARN, "flash", "settings save failed");
            }
            product.settings_dirty = false;
            product.persist_at = now + 3600000;
        }
        bool precise = led_timing || product.button.raw || product.button.pressed ||
                       product.button.single_pending || product.radio.phase != RADIO_SLEEP ||
                       product.display.panel.phase != PANEL_IDLE || product.light_pending ||
                       (product.batch.phase != BATCH_IDLE &&
                        due(now + 1100, product.batch.next));
        if (precise) board_idle();
        else board_product_sleep(!product.active && product.pir_armed);
    }
}
