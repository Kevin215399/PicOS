#include <stdio.h>
#include "pico/stdlib.h"

#include "Communicator.h"
#include "Jobs/BootMaster/JobDescriptions.h"
#include "Jobs/BootMaster/BootMaster.h"

#include "Jobs/WiFi/WifiJob.h"

#include "Jobs/SD/SDManager.h"

#include "Jobs/Updater/UpdateSender.h"
bool StartUpdateRight(Message *unused);
#include "Jobs/Updater/UpdateReceiver.h"
bool UpdateMessageGot(Message *unused);

int main()
{
    stdio_init_all();

#ifdef WIFI_ENABLED
    WiFiInit();
#else
    gpio_set_dir(25, true);
#endif

    SetupComms();

    sleep_ms(1000); // Give time for pico to assign indices

    SendVersionNumber();
    if (picoIndex == STORAGE_PICO)
    {
        InitializeSD();
    }

#ifdef WIFI_ENABLED
    QueueMessage(NEW_MESSAGE, HAS_WIFI, 0, (uint8_t[]){}, 0, true);
#endif

    sleep_ms(1000); // Give time for wifi roll call

    AddReceiveEvent(UpdateMessageGot, UPDATE_MODE);
    AddReceiveEvent(StartUpdateRight, UPDATE_NEIGHBOR);

    if (picoIndex == 0)
    {
        SetupBootMaster();
        RunBootMaster();
    }

    printf("Fin\n");
    while (true)
    {
        sleep_ms(1000);
    }
}
