#ifndef WIFI_JOB_H
#define WIFI_JOB_H

#ifdef CYW43_WL_GPIO_LED_PIN
#define WIFI_ENABLED 1

#include "Common.h"
#include "pico/cyw43_arch.h"

bool WiFiInit()
{
    if (cyw43_arch_init())
    {
        printf("failed to initialise\n");
        return false;
    }
    printf("CYW43 Initiated\n");
    return true;
}
#endif

#endif