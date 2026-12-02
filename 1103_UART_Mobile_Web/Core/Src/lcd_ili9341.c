#include "lcd_ili9341.h"
#include "main.h"
#include "fonts.h"
#include <stdio.h>
#include <string.h>

#define LCD_COMMAND (*(volatile uint16_t *)0x6C000000UL)
#define LCD_DATA    (*(volatile uint16_t *)0x6C000080UL)
#define WHITE 0xffffU
#define BLUE  0x001fU
#define BLACK 0x0000U
#define RED   0xf800U
static const uint16_t WIDTH = 320, HEIGHT = 240;
volatile uint16_t lcd_controller_id;
static char last_time[16], last_date[40], last_temp[24], last_humi[24], last_status[48];

static void command(uint8_t value) { LCD_COMMAND = value; }
static void data(uint16_t value) { LCD_DATA = value; }

static void window(uint16_t x, uint16_t y, uint16_t width, uint16_t height)
{
    uint16_t right = x + width - 1, bottom = y + height - 1;
    command(0x2a); data(x >> 8); data(x & 255); data(right >> 8); data(right & 255);
    command(0x2b); data(y >> 8); data(y & 255); data(bottom >> 8); data(bottom & 255);
    command(0x2c);
}

static void rectangle(uint16_t x, uint16_t y, uint16_t width, uint16_t height, uint16_t color)
{
    if (!width || !height || x + width > WIDTH || y + height > HEIGHT) return;
    window(x, y, width, height);
    for (uint32_t count = (uint32_t)width * height; count; --count) data(color);
}

static void text(uint16_t x, uint16_t y, const char *value, const sFONT *font,
                 uint8_t scale, uint16_t foreground, uint16_t background)
{
    uint16_t row_bytes = (font->Width + 7U) / 8U;
    while (*value && x + font->Width * scale <= WIDTH) {
        uint8_t ch = (uint8_t)*value++;
        if (ch < 32 || ch > 126) ch = '?';
        const uint8_t *glyph = font->table + (ch - 32U) * font->Height * row_bytes;
        window(x, y, font->Width * scale, font->Height * scale);
        for (uint16_t row = 0; row < font->Height; ++row) {
            for (uint8_t sy = 0; sy < scale; ++sy) {
                for (uint16_t col = 0; col < font->Width; ++col) {
                    uint16_t color = glyph[row * row_bytes + col / 8U] & (0x80U >> (col % 8U))
                        ? foreground : background;
                    for (uint8_t sx = 0; sx < scale; ++sx) data(color);
                }
            }
        }
        x += font->Width * scale;
    }
}

static void centered(uint16_t y, const char *value, const sFONT *font,
                     uint8_t scale, uint16_t foreground, uint16_t background)
{
    uint16_t length = (uint16_t)strlen(value) * font->Width * scale;
    uint16_t x = length < WIDTH ? (WIDTH - length) / 2 : 0;
    text(x, y, value, font, scale, foreground, background);
}

static void register_bytes(uint8_t reg, const uint8_t *values, unsigned length)
{
    command(reg);
    for (unsigned i = 0; i < length; ++i) data(values[i]);
}

void LCD_Init(void)
{
    command(0x01); HAL_Delay(10);
    command(0xd3);
    (void)LCD_DATA; (void)LCD_DATA;
    uint16_t high = LCD_DATA;
    lcd_controller_id = (high << 8) | (LCD_DATA & 255U);
    register_bytes(0xcf, (const uint8_t[]){0x00,0xc1,0x30}, 3);
    register_bytes(0xed, (const uint8_t[]){0x64,0x03,0x12,0x81}, 4);
    register_bytes(0xe8, (const uint8_t[]){0x85,0x00,0x78}, 3);
    register_bytes(0xcb, (const uint8_t[]){0x39,0x2c,0x00,0x34,0x02}, 5);
    register_bytes(0xf7, (const uint8_t[]){0x20}, 1);
    register_bytes(0xea, (const uint8_t[]){0x00,0x00}, 2);
    register_bytes(0xc0, (const uint8_t[]){0x23}, 1);
    register_bytes(0xc1, (const uint8_t[]){0x10}, 1);
    register_bytes(0xc5, (const uint8_t[]){0x3e,0x28}, 2);
    register_bytes(0xc7, (const uint8_t[]){0x86}, 1);
    register_bytes(0x36, (const uint8_t[]){0x28}, 1); /* Landscape 320x240, BGR. */
    register_bytes(0x3a, (const uint8_t[]){0x55}, 1);
    register_bytes(0xb1, (const uint8_t[]){0x00,0x18}, 2);
    register_bytes(0xb6, (const uint8_t[]){0x08,0x82,0x27}, 3);
    register_bytes(0xf2, (const uint8_t[]){0x00}, 1);
    register_bytes(0x26, (const uint8_t[]){0x01}, 1);
    register_bytes(0xe0, (const uint8_t[]){0x0f,0x31,0x2b,0x0c,0x0e,0x08,0x4e,0xf1,0x37,0x07,0x10,0x03,0x0e,0x09,0x00}, 15);
    register_bytes(0xe1, (const uint8_t[]){0x00,0x0e,0x14,0x03,0x11,0x07,0x31,0xc1,0x48,0x08,0x0f,0x0c,0x31,0x36,0x0f}, 15);
    command(0x11); HAL_Delay(120);
    command(0x29); HAL_Delay(20);
}

void LCD_DrawUI(void)
{
    rectangle(0, 0, 320, 120, WHITE);
    rectangle(0, 120, 320, 120, BLUE);
    centered(12, "USART Clock + DHT11 Monitor", &Font12, 1, BLACK, WHITE);
    last_time[0] = last_date[0] = last_temp[0] = last_humi[0] = last_status[0] = 0;
}

void LCD_Update(const AppDateTime *time, const DHT11_State *sensor, uint8_t uart_fault)
{
    static const char *weekdays[] = {"", "Monday", "Tuesday", "Wednesday",
                                     "Thursday", "Friday", "Saturday", "Sunday"};
    static const char *states[] = {"WAIT", "OK", "TIMEOUT", "PULSE ERROR", "CHECKSUM ERROR", "DEBUG PAUSE"};
    char value[48];
    snprintf(value, sizeof value, "%02u:%02u:%02u", time->hour, time->minute, time->second);
    if (strcmp(value, last_time)) {
        rectangle(0, 37, 320, 48, WHITE);
        centered(37, value, &Font24, 2, BLACK, WHITE);
        strcpy(last_time, value);
    }
    const char *weekday = time->weekday >= 1 && time->weekday <= 7 ? weekdays[time->weekday] : "?";
    snprintf(value, sizeof value, "%04u-%02u-%02u  %s", time->year, time->month, time->day, weekday);
    if (strcmp(value, last_date)) {
        /* Always erase the full date row before centering the new string.
           Wednesday -> Monday must not leave any trailing pixels. */
        rectangle(0, 98, 320, 14, WHITE);
        centered(98, value, &Font12, 1, BLACK, WHITE);
        strcpy(last_date, value);
    }
    if (sensor->valid)
        snprintf(value, sizeof value, "Temp: %s%u.%u C", sensor->raw[2] & 0x80 ? "-" : "",
                 sensor->raw[2] & 0x7f, sensor->raw[3]);
    else strcpy(value, "Temp: --.- C");
    if (strcmp(value, last_temp)) {
        rectangle(10, 136, 310, 24, BLUE);
        text(10, 136, value, &Font24, 1, WHITE, BLUE);
        strcpy(last_temp, value);
    }
    if (sensor->valid) snprintf(value, sizeof value, "Humi: %u.%u %%RH", sensor->raw[0], sensor->raw[1]);
    else strcpy(value, "Humi: --.- %RH");
    if (strcmp(value, last_humi)) {
        rectangle(10, 170, 310, 24, BLUE);
        text(10, 170, value, &Font24, 1, WHITE, BLUE);
        strcpy(last_humi, value);
    }
    if (uart_fault) strcpy(value, "UART ERROR: RESET TO REALIGN");
    else snprintf(value, sizeof value, "DHT11: %s%s",
                  sensor->status <= DHT_DEBUG_PAUSE ? states[sensor->status] : "ERROR",
                  sensor->status > DHT_OK && sensor->valid ? " (LAST DATA)" : "");
    if (strcmp(value, last_status)) {
        rectangle(10, 214, 310, 14, BLUE);
        text(10, 214, value, &Font12, 1, sensor->status > DHT_OK || uart_fault ? RED : WHITE, BLUE);
        strcpy(last_status, value);
    }
}

