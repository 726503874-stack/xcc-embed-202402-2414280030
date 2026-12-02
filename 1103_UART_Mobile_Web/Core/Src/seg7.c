#include "main.h"
#include "seg7.h"
#define SEG_LATCH (*(volatile uint16_t *)0x68000000UL)
static volatile uint8_t digits[6];
static uint8_t position;
static const uint8_t segments[] = {0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};

void Seg7_Init(void)
{
    /* The schematic has two 74HC573 latches with a shared Q7/NE3-derived LE.
       FSMC D0..7 = segments, D8..13 = six active-low PNP digit selects.
       Bank3 is a latch write port, not actual SRAM; no address line is needed. */
    __HAL_RCC_FSMC_CLK_ENABLE();
    FSMC_Bank1->BTCR[4] = 0;
    FSMC_Bank1->BTCR[5] = 6U | (12U << 8);
    FSMC_Bank1->BTCR[4] = FSMC_BCR1_MBKEN | FSMC_BCR1_MWID_0 | FSMC_BCR1_WREN;
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_10;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Pull = GPIO_PULLUP;
    gpio.Alternate = GPIO_AF12_FSMC;
    HAL_GPIO_Init(GPIOG, &gpio);
    SEG_LATCH = 0xffff;
    position = 0;
}

void Seg7_ShowTime(uint8_t hour, uint8_t minute, uint8_t second)
{
    uint32_t saved = __get_PRIMASK();
    __disable_irq();
    digits[0] = hour / 10; digits[1] = hour % 10;
    digits[2] = minute / 10; digits[3] = minute % 10;
    digits[4] = second / 10; digits[5] = second % 10;
    __set_PRIMASK(saved);
}

void Seg7_ScanIRQ(void)
{
    SEG_LATCH = 0xffff; /* Blank before switching position to reduce ghosting. */
    uint8_t segment = (uint8_t)~segments[digits[position]];
    if (position == 1 || position == 3) segment &= 0x7f;
    uint8_t select = (uint8_t)~(1U << position);
    SEG_LATCH = ((uint16_t)select << 8) | segment;
    if (++position == 6) position = 0;
}

