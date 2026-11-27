#ifndef BOOT_MASTER_H
#define BOOT_MASTER_H

#include "Common.h"
#include "JobDescriptions.h"
#include "Communicator.h"

#define HDMI_PICO 0
#define USB_PICO_MIN 0
#define USB_PICO_MAX 2
#define STORAGE_PICO 4

bool isBootMaster = false;

typedef struct
{
    GeneralList picosWithWiFi;
    uint16_t picoCount;
    GeneralList *picoJobs;
} BootMasterVars;

BootMasterVars *bootMasterVars = NULL;

void SetupBootMaster()
{
    isBootMaster = true;
    bootMasterVars = (BootMasterVars *)malloc(sizeof(BootMasterVars));
    InitializeList(&bootMasterVars->picosWithWiFi);
}

uint16_t ScoreJobCombination()
{
    uint16_t score = 0;
    for (int scorePico = 0; scorePico < bootMasterVars->picoCount; scorePico++)
    {
        for (int scoreJob = 0; scoreJob < bootMasterVars->picoJobs[scorePico].count; scoreJob++)
        {
            const JobInfo *job = jobList[*((uint8_t *)ListGetIndex(&bootMasterVars->picoJobs[scorePico], scoreJob))];
            for (int scorePreference = 0; scorePreference < job->preferenceCount; scorePreference++)
            {
                uint8_t preference = job->preferAdjacent[scorePreference * 2];
                if (scorePico > 0)
                {
                    for (int checkAdjacent = 0; checkAdjacent < bootMasterVars->picoJobs[scorePico - 1].count; checkAdjacent++)
                    {
                        if (*((uint8_t *)ListGetIndex(&bootMasterVars->picoJobs[scorePico - 1], checkAdjacent)) == preference)
                        {
                            printf("Pico %d enjoyed pico %d's job ID %d\n", scorePico, scorePico - 1, job->jobID);
                            score += job->preferAdjacent[scorePreference * 2 + 1];
                        }
                    }
                }
                if (scorePico < bootMasterVars->picoCount - 1)
                {
                    for (int checkAdjacent = 0; checkAdjacent < bootMasterVars->picoJobs[scorePico + 1].count; checkAdjacent++)
                    {
                        if (*((uint8_t *)ListGetIndex(&bootMasterVars->picoJobs[scorePico + 1], checkAdjacent)) == preference)
                        {
                            printf("Pico %d enjoyed pico %d's job ID %d\n", scorePico, scorePico + 1, job->jobID);
                            score += job->preferAdjacent[scorePreference * 2 + 1];
                        }
                    }
                }

                for (int checkAdjacent = 0; checkAdjacent < bootMasterVars->picoJobs[scorePico].count; checkAdjacent++)
                {
                    if (*((uint8_t *)ListGetIndex(&bootMasterVars->picoJobs[scorePico], checkAdjacent)) == preference)
                    {
                        printf("Pico %d enjoyed pico %d's job ID %d\n", scorePico, scorePico, job->jobID);
                        score += job->preferAdjacent[scorePreference * 2 + 1];
                    }
                }
            }
        }
    }
    return score;
}

void RollCall()
{

    uint8_t clusters = 1;
    bootMasterVars->picoCount = 0;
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

        // Check for roll call responses
        for (int i = 0; i < messagesIn.count; i++)
        {
            Message *message = (Message *)ListGetIndex(&messagesIn, i);
            if (message->type == ROLL_CALL && message->code == ACK)
            {
                clusterResponses[message->source % 6] = true;
                free(message->data);
                free(DeleteListElement(&messagesIn, i));
                i--;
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
                bootMasterVars->picoCount++;
            }
        }
        if (!clusterFull)
        {
            // Reached last cluster
            break;
        }
    }
    printf("Detected %d picos\n", bootMasterVars->picoCount);

    bootMasterVars->picoJobs = (GeneralList *)malloc(sizeof(GeneralList) * bootMasterVars->picoCount);
    for (int i = 0; i < bootMasterVars->picoCount; i++)
    {
        InitializeList(&bootMasterVars->picoJobs[i]);
    }
    bool jobsAssigned[TOTAL_JOBS] = {false};
    // Assign jobs to constant picos
    for (int i = 0; i < bootMasterVars->picoCount; i++)
    {
        if (i == HDMI_PICO)
        {
            jobsAssigned[JOB_HDMI] = true;
            PushByte(&bootMasterVars->picoJobs[i], JOB_HDMI);
        }
        if (i >= USB_PICO_MIN && i <= USB_PICO_MAX)
        {
            jobsAssigned[JOB_USB] = true;
            PushByte(&bootMasterVars->picoJobs[i], JOB_USB);
        }
        if (i == STORAGE_PICO)
        {
            jobsAssigned[JOB_STORAGE] = true;
            PushByte(&bootMasterVars->picoJobs[i], JOB_STORAGE);
        }
    }
    if (bootMasterVars->picosWithWiFi.count > 0)
    {
        jobsAssigned[JOB_WIFI] = true;
        PushByte(&bootMasterVars->picoJobs[*((uint8_t *)PeekListFirst(&bootMasterVars->picosWithWiFi))], JOB_WIFI);
    }
    while (true)
    {
        uint16_t highestScore = 0;
        uint8_t highestJob = 0;
        // Search for most lucrative job
        for (int i = 0; i < TOTAL_JOBS; i++)
        {
            if (jobsAssigned[i])
                continue;
            uint16_t jobPossibleScore = 0;
            for (int j = 0; j < jobList[i]->preferenceCount; j++)
            {
                if (jobsAssigned[jobList[i]->preferAdjacent[j * 2]]) // if preference exists already, then add it to possible score
                    jobPossibleScore += jobList[i]->preferAdjacent[j * 2 + 1];
            }
            if (jobPossibleScore > highestScore)
            {
                highestScore = jobPossibleScore;
                highestJob = i;
            }
        }
        uint8_t highestPosition = 0;
        highestScore = 0;
        for (int i = 0; i < bootMasterVars->picoCount; i++)
        {
            PushByte(&bootMasterVars->picoJobs[i], highestJob);
            uint16_t score = ScoreJobCombination();

            if (score > highestScore)
            {
                highestScore = score;
                highestPosition = i;
            }

            printf("Putting pico in position %d creates score of %d\n", i, score);
            free(PopList(&bootMasterVars->picoJobs[i]));
        }
        printf("Best position: %d\n", highestPosition);
        PushByte(&bootMasterVars->picoJobs[highestPosition], highestJob);

        jobsAssigned[highestJob] = true;

        bool allAssigned = true;
        for (int i = 0; i < TOTAL_JOBS; i++)
        {
            if (i == JOB_WIFI)
                continue;
            if (!jobsAssigned[i])
                allAssigned = false;
        }
        if (allAssigned)
            break;
    }

    printf("Complete!\n");
    for (int i = 0; i < bootMasterVars->picoCount; i++)
    {
        printf("Pico %d: ", i);
        uint8_t *data = (uint8_t *)malloc(bootMasterVars->picoJobs[i].count);
        for (int x = 0; x < bootMasterVars->picoJobs[i].count; x++)
        {
            uint8_t job = *((uint8_t *)ListGetIndex(&bootMasterVars->picoJobs[i], x));
            data[x] = job;
            printf("%d ", job);
        }
        printf("\n");

        QueueMessage(NEW_MESSAGE, ASSIGN_ROLL, i, data, bootMasterVars->picoJobs[i].count, true);
    }
}

void RunBootMaster()
{

    // Check for wifi responses
    for (int i = 0; i < messagesIn.count; i++)
    {
        Message *message = (Message *)ListGetIndex(&messagesIn, i);

        if (message->type == HAS_WIFI)
        {
            printf("Pico %d has wifi\n", message->source);
            PushByte(&bootMasterVars->picosWithWiFi, message->source);
            free(message->data);
            free(DeleteListElement(&messagesIn, i));
            i--;
        }
    }

    RollCall();
}

#endif