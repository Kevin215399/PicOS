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
    int lastCount = -1;
    while (true)
    {

        // printf("Dma tx channel busy? %d\n",(uint8_t)dma_channel_is_busy(transactionIn.dma_tx));
        // printf("Dma rx channel busy? %d\n",(uint8_t)dma_channel_is_busy(transactionIn.dma_rx));

        if (picoIndex == 0)
        {
            int count = dma_hw->ch[transactionOut.dma_rx].transfer_count;
            printf("received bytes left: %d\n", count);

            uint32_t status = spi_get_hw(spi0)->sr;
            printf("SR: %08lx\n", status);

            printf("Busy: %d\n", (int)dma_channel_is_busy(transactionOut.dma_rx));
            printf("irq status: %d\n", (int)dma_channel_get_irq0_status(transactionOut.dma_rx));
        }
        else
        {
            int count = dma_hw->ch[transactionIn.dma_rx].transfer_count;
            printf("received bytes left: %d\n", count);
            count = dma_hw->ch[transactionIn.dma_tx].transfer_count;
            printf("seny bytes left: %d\n", count);

            printf("Byte in 0: %d\n", transactionIn.handshakeIn[0]);

            uint32_t status = spi_get_hw(spi1)->sr;
            printf("SR: %08lx\n", status);

            printf("Busy: %d\n", (int)dma_channel_is_busy(transactionIn.dma_rx));
            printf("irq status: %d\n", (int)dma_channel_get_irq0_status(transactionIn.dma_rx));

            spi_hw_t *hw = spi_get_hw(spi1);

            printf("CR0: %08lx\n", (unsigned long)hw->cr0);
            printf("CR1: %08lx\n", (unsigned long)hw->cr1);
        }

        if (picoIndex == 0)
        {
            printf("out: ");
            for (int i = 0; i < POLL_BUFFER_LENGTH; i++)
                printf("%d ", transactionOut.handshakeOut[i]);
            printf("\nin: ");
            for (int i = 0; i < POLL_BUFFER_LENGTH; i++)
                printf("%d ", transactionOut.handshakeIn[i]);
            printf("\n");
        }
        else
        {
            printf("out: ");
            for (int i = 0; i < POLL_BUFFER_LENGTH; i++)
                printf("%d ", transactionIn.handshakeOut[i]);
            printf("\nin: ");
            for (int i = 0; i < POLL_BUFFER_LENGTH; i++)
                printf("%d ", transactionIn.handshakeIn[i]);
            printf("\n");
        }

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
