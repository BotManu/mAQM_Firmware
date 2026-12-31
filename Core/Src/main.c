#include "board.h"
#include "station.h"
#include "debug_log.h"

int main(void)
{
    if (!board_init()) {
        for (;;) {
            board_idle();
        }
    }

    Station station;
    station_init(&station, board_scd4x_port(), board_sensor_bus(),
                 board_serial_output(), board_panel_port(), board_pir_read);
    debug_log(board_serial_output(), board_now_ms(NULL), DEBUG_INFO, "pir", board_pir_source());
    for (;;) {
        station_step(&station);
        board_idle();
    }
}
