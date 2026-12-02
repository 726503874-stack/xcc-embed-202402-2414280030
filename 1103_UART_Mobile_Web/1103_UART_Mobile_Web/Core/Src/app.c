#include "app.h"
#include "main.h"
#include "clock.h"
#include "protocol.h"
#include "dht11.h"
#include "lcd_ili9341.h"
#include "seg7.h"
#include "tim.h"

static uint8_t previous_keys = 7, stable_keys = 7;
static uint32_t keys_changed_at, lcd_updated_at;
static uint32_t last_reported_attempt;

static void keys_task(void)
{
    uint8_t keys = (uint8_t)(GPIOE->IDR & 7U);
    uint32_t now = HAL_GetTick();
    if (keys != previous_keys) {
        previous_keys = keys;
        keys_changed_at = now;
    }
    if ((uint32_t)(now - keys_changed_at) >= 25 && keys != stable_keys) {
        uint8_t pressed = stable_keys & (uint8_t)~keys;
        stable_keys = keys;
        for (uint8_t field = 0; field < 3; ++field)
            if (pressed & (1U << field)) Clock_Adjust(field);
    }
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *timer)
{
    if (timer->Instance == TIM6) Clock_Tick1s();
    if (timer->Instance == TIM7) Seg7_ScanIRQ();
}

void App_Init(void)
{
    /* TIM2 is a 1 MHz wall-clock counter used only for sensor timeouts.
       It intentionally continues during debug halts, unlike DWT CYCCNT. */
    __HAL_RCC_TIM2_CLK_ENABLE();
    TIM2->PSC = 83;
    TIM2->ARR = 0xffffffffU;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->SR = 0;
    TIM2->CR1 = TIM_CR1_CEN;
    DBGMCU->APB1FZ &= ~DBGMCU_APB1_FZ_DBG_TIM2_STOP;
    Clock_Init();
    Seg7_Init();
    AppDateTime time;
    Clock_Get(&time);
    Seg7_ShowTime(time.hour, time.minute, time.second);
    __HAL_TIM_CLEAR_FLAG(&htim6, TIM_FLAG_UPDATE);
    __HAL_TIM_CLEAR_FLAG(&htim7, TIM_FLAG_UPDATE);
    HAL_NVIC_ClearPendingIRQ(TIM6_DAC_IRQn);
    HAL_NVIC_ClearPendingIRQ(TIM7_IRQn);
    HAL_TIM_Base_Start_IT(&htim6);
    HAL_TIM_Base_Start_IT(&htim7);
    LCD_Init();
    LCD_DrawUI();
    DHT11_Init();
    Protocol_Init();
    lcd_updated_at = HAL_GetTick() - 100;
}

void App_Task(void)
{
    Protocol_Task();
    keys_task();
    DHT11_Task();
    DHT11_State sensor = dht11;
    uint32_t completed = sensor.successes + sensor.failures;
    if (completed != last_reported_attempt) {
        last_reported_attempt = completed;
        Protocol_ReportSensor(&sensor);
    }
    AppDateTime time;
    Clock_Get(&time);
    Seg7_ShowTime(time.hour, time.minute, time.second);
    /* Defer drawing for ~5 ms while sensor edge capture is active.
       No interrupts are blocked by the display code. */
    if (!DHT11_Capturing() && (uint32_t)(HAL_GetTick() - lcd_updated_at) >= 100) {
        lcd_updated_at = HAL_GetTick();
        LCD_Update(&time, &sensor, protocol_stats.alignment_lost);
    }
}

