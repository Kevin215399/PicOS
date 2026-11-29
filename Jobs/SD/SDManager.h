#ifndef SD_MANAGER_H
#define SD_MANAGER_H

#include "Common.h"

#include "Communicator.h"
#include "hw_config.h"
#include "f_util.h"
#include "ff.h"
#include "pico/sync.h"

#define SD_CS 15
#define SD_SCK 2
#define SD_MOSI 3
#define SD_MISO 4


typedef struct {
    FATFS fs;
    critical_section_t sdClaimSection;
} SDVars;

SDVars *sdVars = NULL;


bool FileExists(char* path){
    FILINFO fileInfo;
    FRESULT fileResult = f_stat(path,&fileInfo);
    if(fileResult == FR_OK){
        return true;
    }
    return false;
}

void SuspendPolling();
void RestartPolling();



void InitializeSD(){

    sdVars = malloc(sizeof(SDVars));

    critical_section_init(&sdVars->sdClaimSection);

    critical_section_enter_blocking(&sdVars->sdClaimSection);
    SuspendPolling();
    critical_section_exit(&sdVars->sdClaimSection);

    retryInit:
    FRESULT fr = f_mount(&sdVars->fs, "", 1);
    if (FR_OK != fr) {
        printf("f_mount error: %s (%d)\n", FRESULT_str(fr), fr);
        sleep_ms(100);
        goto retryInit;
    }

    char versionNameBuffer[32];


    RestartPolling();
}
#endif