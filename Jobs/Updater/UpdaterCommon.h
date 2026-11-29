#ifndef UPDATER_COMMON_H
#define UPDATER_COMMON_H
#include "build/Version.h"

#include "pico/flash.h"
#include "hardware/flash.h"


#define FLASH_BLOCK_LEN 512

// Required to tell how large flash is
extern char __flash_binary_start;
extern char __flash_binary_end;

typedef struct
{
    uint8_t data[FLASH_BLOCK_LEN];
    uint16_t size;
    uint32_t block;
} UpdateInfo;

#endif