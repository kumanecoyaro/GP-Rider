#include "game.h"

int main(bool hard)
{
    SYS_disableInts();
    VDP_setAutoInc(2);
    SYS_enableInts();
    JOY_init();
    while (TRUE) race_run(title_run());
    return 0;
}
