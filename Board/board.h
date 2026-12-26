#ifndef BOARD_H
#define BOARD_H

#include "scd4x.h"
#include "serial_output.h"

bool board_init(void);
uint32_t board_now_ms(void *context);
void board_idle(void);
Scd4xPort board_scd4x_port(void);
SerialOutput board_serial_output(void);

#endif
