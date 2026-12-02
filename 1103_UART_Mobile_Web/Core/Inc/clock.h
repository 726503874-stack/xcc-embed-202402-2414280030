#ifndef APP_CLOCK_H
#define APP_CLOCK_H
#include <stdint.h>
typedef struct {
    uint16_t year;
    uint8_t month, day, weekday, hour, minute, second;
} AppDateTime;
void Clock_Init(void);
uint8_t Clock_Valid(const AppDateTime *value);
void Clock_Get(AppDateTime *value);
void Clock_Set(const AppDateTime *value);
void Clock_Tick1s(void);
void Clock_Adjust(uint8_t field);
#endif

