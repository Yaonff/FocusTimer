#include <stdio.h>
#include <stdlib.h>
#include "timer_config.h"

int main(void)
{
    if (timer_config_is_valid()) {
        fputs("Conflicting face/preset configuration was accepted\n", stderr);
        return EXIT_FAILURE;
    }
    puts("PASS: invalid face/pause/preset configuration rejected before service startup");
    return EXIT_SUCCESS;
}
