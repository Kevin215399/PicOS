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