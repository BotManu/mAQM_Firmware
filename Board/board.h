#ifndef BOARD_H
#define BOARD_H

#include "scd4x.h"
#include "panel.h"
#include "serial_output.h"

bool board_init(void);
uint32_t board_now_ms(void *context);
void board_idle(void);
SensirionBus board_sensor_bus(void);
Scd4xPort board_scd4x_port(void);
SerialOutput board_serial_output(void);
PanelPort board_panel_port(void);
bool board_pir_read(uint16_t *counts);
const char *board_pir_source(void);
bool board_product_init(void);
void board_sensor_power(bool enabled);
void board_co2_power_on(void);
bool board_sensor_bus_recover(void);
bool board_aux_write(uint8_t address, const uint8_t *data, size_t length);
bool board_aux_read(uint8_t address, uint8_t *data, size_t length);
bool board_aux_reg(uint8_t address, uint8_t reg, uint8_t *data, size_t length);
uint16_t board_battery_mv(void);
bool board_button(void);
void board_indicators(bool green, bool red);
void board_product_sleep(bool pir_watch);
bool board_pir_interrupt(void);
bool board_rtc_set(unsigned year, unsigned month, unsigned day, unsigned hour, unsigned minute,
                   unsigned second);
bool board_rtc_read(char timestamp[20]);
uint32_t board_calendar_minutes(char date[11], char time[6]);
bool board_console_byte(uint8_t *byte);
bool board_radio_send(const char *command);
bool board_radio_byte(uint8_t *byte);
void board_flash_select(bool selected);
uint8_t board_flash_byte(uint8_t byte);

#endif
