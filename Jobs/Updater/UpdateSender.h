#ifndef UPDATER_TX_H
#define UPDATER_TX_H
#include "Communicator.h"
#include "Common.h"
#include "UpdaterCommon.h"

#define MAX_PACKETS_QUEUED 5

static bool updateNeighbor = false;
static UpdateInfo *updateInfo = NULL;
static uint32_t totalBlocks = 0;
static uintptr_t flashSize = 0;
static uint32_t currentBlock = 0;

static bool updateNeighborConfirmed = false;

static uint32_t packetsInQueue = 0;

bool UpdatePacketReceived(Message *response);

// send the version number to master
void SendVersionNumber()
{
    
    QueueMessage(NEW_MESSAGE, SEND_VERSION, 0,
                 (uint8_t[5]){(uint8_t)MAJOR_VERSION,
                              ((uint16_t)MINOR_VERSION) & 0xFF,
                              (((uint16_t)MINOR_VERSION) >> 8) & 0xFF,
                              ((uint16_t)PATCH_VERSION) & 0xFF,
                              (((uint16_t)PATCH_VERSION) >> 8) & 0xFF},
                 5, true);
}

void SendUpdate()
{
    if (currentBlock >= totalBlocks)
    {
        return;
    }
    printf("Queue update packet\n");
    UpdateInfo *info = malloc(sizeof(UpdateInfo));
    info->block = currentBlock;
    info->size = FLASH_BLOCK_LEN;

    const uint8_t *flash_ptr = (const uint8_t *)(XIP_BASE + currentBlock * FLASH_BLOCK_LEN);
    memcpy(info->data, flash_ptr, FLASH_BLOCK_LEN);

    QueueMessageWithCallback(NEW_MESSAGE, UPDATE_PACKET, picoIndex + 1, (uint8_t *)info, sizeof(UpdateInfo), UpdatePacketReceived);

    free(info);


    currentBlock++;
    packetsInQueue++;

    printf("Queued update packet. Packets in queue: %d\n", packetsInQueue);

    if (packetsInQueue < MAX_PACKETS_QUEUED)
    {
        SendUpdate();
    }
}

bool UpdatePacketReceived(Message *response)
{
    printf("Update Packet was acknowledged\n");
    packetsInQueue--;
    SendUpdate();
    return true;
}

bool UpdateModeAck(Message *response)
{
    printf("Update Mode was acknowledged\n");
    updateNeighborConfirmed = true;
    SendUpdate();
    return true;
}

bool StartUpdateRight(Message*unused)
{
    if (updateNeighbor)
    {
        return false;
    }
    updateNeighbor = true;

    uintptr_t flashStart = (uintptr_t)&__flash_binary_start;
    uintptr_t flashEnd = (uintptr_t)&__flash_binary_end;
    flashSize = flashEnd - flashStart;
    printf("Program flash size: %08x\n", flashSize);

    currentBlock = 0;
    totalBlocks = flashSize / FLASH_BLOCK_LEN + (flashSize % FLASH_BLOCK_LEN != 0); // Use modulo to round up

    QueueMessageWithCallback(NEW_MESSAGE, UPDATE_MODE, picoIndex + 1, (uint8_t[]){}, 0, UpdateModeAck);

    return true;
}

#endif