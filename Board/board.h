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

#endif
