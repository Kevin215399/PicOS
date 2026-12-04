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

    sleep_ms(5000); // Give time for serial

#ifdef WIFI_ENABLED
    WiFiInit();
#else
    gpio_init(25);
    gpio_set_dir(25, true);
#endif

    printf("Setting up communication\n");
    SetupComms();

    // sleep_ms(1000); // Give time for pico to assign indices
    /*
    printf("sending version num\n");
        SendVersionNumber();
        if (picoIndex == STORAGE_PICO)
        {
            InitializeSD();
        }

    #ifdef WIFI_ENABLED
    printf("sending wifi on\n");
        QueueMessage(NEW_MESSAGE, HAS_WIFI, 0, (uint8_t[]){}, 0, true);
    #endif

        sleep_ms(1000); // Give time for wifi roll call

       // AddReceiveEvent(UpdateMessageGot, UPDATE_MODE);
        //AddReceiveEvent(StartUpdateRight, UPDATE_NEIGHBOR);

        if (picoIndex == 0)
        {
            SetupBootMaster();
            RunBootMaster();
        }*/

    printf("Fin\n");
    int lastCount = -1;
    while (true)
    {

        // printf("Dma tx channel busy? %d\n",(uint8_t)dma_channel_is_busy(transactionIn.dma_tx));
        // printf("Dma rx channel busy? %d\n",(uint8_t)dma_channel_is_busy(transactionIn.dma_rx));
       /* int count = dma_hw->ch[transactionIn.dma_rx].transfer_count;
        if (count != lastCount)
        {
            printf("received bytes left: %d\n", count);
            lastCount = count;
        }*/
       sleep_ms(1);

        /*
                if(messagesIn.count >0){
                    printf("got message:\n");
                    Message* message = PeekListFirst(&messagesIn);
                    for(int i = 0; i < message->length; i++){
                        printf("%d ", message->data[i]);
                    }
                    printf("\n");
                } else {
                    printf("no messages\n");
                }*/
    }
}
