#ifndef APP_LCD_ILI9341_H
#define APP_LCD_ILI9341_H
#include "clock.h"
#include "dht11.h"
#include <stdint.h>
extern volatile uint16_t lcd_controller_id;
void LCD_Init(void);
void LCD_DrawUI(void);
void LCD_Update(const AppDateTime *time, const DHT11_State *sensor, uint8_t uart_fault);
#endif

