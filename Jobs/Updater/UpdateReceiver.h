#ifndef UPDATER_RX_H
#define UPDATER_RX_H
#include "Communicator.h"
#include "Common.h"
#include "UpdaterCommon.h"

static uint32_t flashRange = 0;

void __no_inline_not_in_flash_func(WritePacket)(void *param)
{
    uint32_t interruptState = save_and_disable_interrupts();
    UpdateInfo *packet = (UpdateInfo *)param;

    if (packet->block * FLASH_BLOCK_LEN >= flashRange * FLASH_SECTOR_SIZE)
    {
        flash_range_erase(flashRange * FLASH_SECTOR_SIZE + XIP_BASE, FLASH_SECTOR_SIZE);
        flashRange++;
    }
    flash_range_program(packet->block * FLASH_BLOCK_LEN + XIP_BASE, packet->data, packet->size);

    restore_interrupts(interruptState);
}
void __no_inline_not_in_flash_func(UpdatePacketReader)()
{
    while (true)
    {
        Message *updateMessage = FindReceivedMessageByType(UPDATE_PACKET);
        if (updateMessage == NULL)
            continue;

        if (updateMessage->code != NEW_MESSAGE)
            continue;

        if (updateMessage->length != sizeof(UpdateInfo))
        {
            printf("Update packet is not the right size\n");
            continue;
        }

        UpdateInfo info = {0};
        memcpy(&info, updateMessage->data, updateMessage->length);

        flash_safe_execute(WritePacket, &info, UINT32_MAX);
    }
}

bool UpdateMessageGot(Message *unused)
{
    UpdatePacketReader();
    return true;
}

#endif