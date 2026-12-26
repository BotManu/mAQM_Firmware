#include "board.h"
#include "station.h"

int main(void)
{
    if (!board_init()) {
        for (;;) {
            board_idle();
        }
    }

    Station station;
    station_init(&station, board_scd4x_port(), board_serial_output());
    for (;;) {
        station_step(&station);
        board_idle();
    }
}
