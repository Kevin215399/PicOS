#ifndef COMMON
#define COMMON


#include <stdio.h>
#include <stdlib.h>
#include "math.h"
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "malloc.h"
#include "string.h"
#include "GeneralList.h"

#define NO_DEBUG 0
#define PRINT_ONLY 1
#define PRINT_AND_DELAY 2

//change this
#define DEBUG_MODE PRINT_AND_DELAY

#define printfAlways(...) printf(__VA_ARGS__)
#if DEBUG_MODE != NO_DEBUG

#define debugPrintf(...) printf(__VA_ARGS__)

#if DEBUG_MODE == PRINT_AND_DELAY
#define delay(x) sleep_ms(x)
#else
#define delay(x) \
    do           \
    {            \
    } while (0)
#endif

#else

#define debugPrintf(...) \
    do                   \
    {                    \
    } while (0)

#define delay(x) \
    do           \
    {            \
    } while (0)
    
#endif



int min(int a, int b)
{
    return a < b ? a : b;
}
int max(int a, int b)
{
    return a > b ? a : b;
}
int IntLength(int value)
{
    int numberLength = 1;
    if (abs(value) != 0)
    {
        numberLength = (int)(log10(abs(value))) + 1;
    }
    if (abs(value) != value)
    {
        numberLength += 1;
    }
    return numberLength;
}
int UintLength(uint32_t value)
{
    int numberLength = 1;
    if (value != 0)
    {
        numberLength = (int)(log10(value)) + 1;
    }
    return numberLength;
}
#endif