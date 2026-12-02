#ifndef APP_SEG7_H
#define APP_SEG7_H
#include <stdint.h>
void Seg7_Init(void);
void Seg7_ScanIRQ(void);
void Seg7_ShowTime(uint8_t hour, uint8_t minute, uint8_t second);
#endif

