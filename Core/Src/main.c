#include "board.h"
#include "product.h"

int main(void)
{
    if (!board_init()) {
        for (;;) {
            board_idle();
        }
    }

    product_run();
}
