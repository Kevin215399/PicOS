#ifndef JOB_DESCRIPTIONS_H
#define JOB_DESCRIPTIONS_H

typedef enum
{
    ANY_PICO,
    NEED_WIFI,
    NEED_HDMI,
    NEED_USB,
    NEED_SD
} JobQualifier;

typedef struct JobInfo
{
    uint8_t jobID;
    uint16_t requiredRamKB;
    bool mutiCore;
    JobQualifier qualifier;

    uint8_t *preferAdjacent;
    uint8_t preferenceCount;

    bool fillRest;
} JobInfo;

#define JOB_KERNEL 0
#define JOB_HDMI 1
#define JOB_STORAGE 2
#define JOB_USB 3
#define JOB_WIFI 4
#define JOB_USER_PROG 5


const JobInfo kernelJob =
    {
        JOB_KERNEL, 100,
        false, ANY_PICO,
        (uint8_t[]){JOB_HDMI, 20, JOB_STORAGE, 5, JOB_USB, 5, JOB_USER_PROG, 5, JOB_WIFI, 10}, 5,
        false};

const JobInfo hdmiJob =
    {
        JOB_HDMI, 100,
        false, NEED_HDMI,
        (uint8_t[]){}, 0,
        false};

const JobInfo storageJob =
    {
        JOB_STORAGE, 20,
        false, NEED_SD,
        (uint8_t[]){}, 0,
        false};

const JobInfo usbJob =
    {
        JOB_USB, 6,
        false, NEED_USB,
        (uint8_t[]){}, 0,
        true};

const JobInfo wifiJob =
    {
        JOB_WIFI, 20,
        false, NEED_WIFI,
        (uint8_t[]){JOB_KERNEL, 10}, 1,
        true};

const JobInfo userJob =
    {
        JOB_USER_PROG, 256,
        false, ANY_PICO,
        (uint8_t[]){JOB_KERNEL, 5, JOB_STORAGE, 15}, 2,
        true};

const JobInfo *jobList[] ={
    &kernelJob,
    &hdmiJob,
    &storageJob,
    &usbJob,
    &wifiJob,
    &userJob
};
#define TOTAL_JOBS 6

#endif