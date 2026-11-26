#include <stdio.h>
#include "pico/stdlib.h"
#include "Communicator.h"
#include "JobDescriptions.h"

#define HDMI_PICO 0
#define USB_PICO_MIN 0
#define USB_PICO_MAX 2
#define STORAGE_PICO 4
int main()
{
    stdio_init_all();

    gpio_set_dir(25, true);

    SetupComms();

    sleep_ms(1000); // Give time for pico to assign indices

    uint8_t clusters = 1;
    uint8_t picoCount = 0;
    while (true)
    {
        for (int i = 0; i < 6; i++)
        {
            if (i == 0 && clusters == 1)
                continue; // No need to poll self
            QueueMessage(NEW_MESSAGE, ROLL_CALL, (clusters - 1) * 6 + i, (uint8_t[]){}, 0, false);
        }
        sleep_ms(3000); // wait for responses

        bool clusterResponses[6] = {false};
        if (clusters == 1)
            clusterResponses[0] = true; // self is here

        //Check for roll call responses
        for (int i = 0; i < messagesIn.count; i++)
        {
            Message *message = (Message *)ListGetIndex(&messagesIn, i);
            if (message->type == ROLL_CALL && message->code == ACK)
            {
                clusterResponses[message->source % 6] = true;
            }
        }

        bool clusterFull = true;
        for (int i = 0; i < 6; i++)
        {
            if (!clusterResponses[i])
            {
                clusterFull = false;
            }
            else
            {
                picoCount++;
            }
        }
        if (!clusterFull)
        {
            // Reached last cluster
            break;
        }
    }
    printf("Detected %d picos\n", picoCount);

    GeneralList *picoJobs = (GeneralList*)malloc(sizeof(GeneralList)*picoCount);
    bool jobsAssigned[TOTAL_JOBS] = {false};
    //Assign jobs to constant picos 
    for(int i = 0; i < picoCount; i++){
        if(i == HDMI_PICO){
            jobsAssigned[JOB_HDMI] = true;
            PushByte(&picoJobs[i],JOB_HDMI);
        }
        if(i >= USB_PICO_MIN && i <= USB_PICO_MAX){
            jobsAssigned[JOB_USB] = true;
            PushByte(&picoJobs[i],JOB_USB);
        }
        if(i == STORAGE_PICO){
            jobsAssigned[JOB_STORAGE] = true;
            PushByte(&picoJobs[i],JOB_STORAGE);
        }
    }

    printf("Fin\n");
    while (true)
    {
        sleep_ms(1000);
    }
}
