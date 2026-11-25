#include <stdio.h>
#include "pico/stdlib.h"
#include "Communicator.h"

int main()
{
    stdio_init_all();

    gpio_set_dir(25,true);

    SetupComms();



    printf("Fin\n");
    while (true)
    {
        sleep_ms(1000);
    }
}
