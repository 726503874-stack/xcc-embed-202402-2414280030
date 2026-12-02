#include "clock.h"
#include "main.h"
#include "build_time.h"
static volatile AppDateTime current;

uint8_t Clock_Valid(const AppDateTime *value)
{
    static const uint8_t days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (!value || value->year < 2000 || value->year > 2099 ||
        value->month < 1 || value->month > 12 || value->weekday < 1 ||
        value->weekday > 7 || value->hour > 23 || value->minute > 59 ||
        value->second > 59) return 0;
    uint8_t limit = days[value->month - 1];
    if (value->month == 2 && value->year % 4 == 0) ++limit;
    return value->day >= 1 && value->day <= limit;
}

void Clock_Init(void)
{
    const AppDateTime initial = {BUILD_YEAR, BUILD_MONTH, BUILD_DAY,
        BUILD_WEEKDAY, BUILD_HOUR, BUILD_MINUTE, BUILD_SECOND};
    current = initial;
}

void Clock_Get(AppDateTime *value)
{
    uint32_t saved = __get_PRIMASK();
    __disable_irq();
    *value = current;
    __set_PRIMASK(saved);
}

void Clock_Set(const AppDateTime *value)
{
    if (!Clock_Valid(value)) return;
    uint32_t saved = __get_PRIMASK();
    __disable_irq();
    current = *value;
    __set_PRIMASK(saved);
}

void Clock_Tick1s(void)
{
    if (++current.second < 60) return;
    current.second = 0;
    if (++current.minute < 60) return;
    current.minute = 0;
    if (++current.hour < 24) return;
    current.hour = 0;
    /* Basic task uses a software clock; date and weekday do not advance. */
}

void Clock_Adjust(uint8_t field)
{
    uint32_t saved = __get_PRIMASK();
    __disable_irq();
    if (field == 0) current.hour = (uint8_t)((current.hour + 1) % 24);
    if (field == 1) current.minute = (uint8_t)((current.minute + 1) % 60);
    if (field == 2) current.second = (uint8_t)((current.second + 1) % 60);
    __set_PRIMASK(saved);
}

