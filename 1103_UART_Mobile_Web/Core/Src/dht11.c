#include "main.h"
#include "dht11.h"
volatile DHT11_State dht11;
static volatile uint32_t highs[41], rising;
static volatile uint8_t count, armed, saw_low, saw_rise, debug_halt_seen;
static uint32_t finished_at, started_at, capture_cycles;
static uint8_t phase;

/* PC13 has R25 4.7K external pullup. Always release high, never drive high. */
static void idle_output(void)
{
    GPIOC->BSRR = GPIO_PIN_13;
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_13;
    gpio.Mode = GPIO_MODE_OUTPUT_OD;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOC, &gpio);
}

void DHT11_Init(void)
{
    dht11 = (DHT11_State){0};
    dht11.status = DHT_WAITING;
    phase = armed = 0;
    EXTI->IMR &= ~GPIO_PIN_13;
    idle_output();
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    finished_at = HAL_GetTick();
}

uint8_t DHT11_Capturing(void) { return phase == 2; }

void DHT11_EdgeIRQ(void)
{
    uint32_t cycles = DWT->CYCCNT;
    if (!armed) return;
    /* S_HALT itself is not sticky. Latch debugger evidence conservatively in
       main; attaching a debugger alone is never claimed to prove a CPU pause. */
    if (GPIOC->IDR & GPIO_PIN_13) {
        if (saw_low) {
            rising = cycles;
            saw_rise = 1;
        }
    } else {
        saw_low = 1;
        if (saw_rise && count < 41) {
            highs[count] = cycles - rising;
            __DMB();
            ++count;
            saw_rise = 0;
        }
    }
}

uint8_t DHT11_Decode(const uint32_t *pulses, uint32_t cycles_per_us, uint8_t *raw)
{
    for (unsigned i = 0; i < 5; ++i) raw[i] = 0;
    if (!cycles_per_us) return DHT_PULSE_ERROR;
    uint32_t response_us = pulses[0] / cycles_per_us;
    if (response_us < 50 || response_us > 110) return DHT_PULSE_ERROR;
    for (unsigned i = 0; i < 40; ++i) {
        uint32_t us = pulses[i + 1] / cycles_per_us;
        if (us < 15 || us > 100) return DHT_PULSE_ERROR;
        raw[i / 8] = (uint8_t)((raw[i / 8] << 1) | (us > 48));
    }
    if ((uint8_t)(raw[0] + raw[1] + raw[2] + raw[3]) != raw[4])
        return DHT_CHECKSUM_ERROR;
    return DHT_OK;
}

void DHT11_Task(void)
{
    uint32_t now = HAL_GetTick();
    if (phase == 0) {
        if ((uint32_t)(now - finished_at) < 2100) return;
        ++dht11.attempts;
        armed = 0;
        EXTI->IMR &= ~GPIO_PIN_13;
        idle_output();
        GPIOC->BSRR = (uint32_t)GPIO_PIN_13 << 16;
        started_at = now;
        phase = 1;
        return;
    }
    if (phase == 1) {
        if ((uint32_t)(now - started_at) < 20) return;
        count = saw_low = saw_rise = debug_halt_seen = 0;
        /* TIM2 continues while the CPU is stopped (DBG_TIM2_STOP cleared).
           Comparing it with DWT, which stops on debug halt, detects a pause. */
        capture_cycles = DWT->CYCCNT;
        TIM2->CNT = 0;
        EXTI->IMR &= ~GPIO_PIN_13;
        /* Configure EXTI while still holding low, then release by switching
           MODER to input. The host's release edge must not count as a bit. */
        uint32_t saved = __get_PRIMASK();
        __disable_irq();
        GPIOC->BSRR = (uint32_t)GPIO_PIN_13 << 16;
        GPIO_InitTypeDef gpio = {0};
        gpio.Pin = GPIO_PIN_13;
        gpio.Mode = GPIO_MODE_IT_RISING_FALLING;
        gpio.Pull = GPIO_NOPULL;
        armed = 1;
        __HAL_GPIO_EXTI_CLEAR_IT(GPIO_PIN_13);
        HAL_GPIO_Init(GPIOC, &gpio);
        started_at = now;
        __set_PRIMASK(saved);
        phase = 2;
        return;
    }
    if (count < 41 && TIM2->CNT < 12000U) return;
    armed = 0;
    EXTI->IMR &= ~GPIO_PIN_13;
    uint32_t elapsed = TIM2->CNT;
    uint32_t cpu_elapsed = (DWT->CYCCNT - capture_cycles) / (SystemCoreClock / 1000000U);
    debug_halt_seen = (CoreDebug->DHCSR & CoreDebug_DHCSR_C_DEBUGEN_Msk) &&
                      elapsed > cpu_elapsed + 1000U;
    idle_output();
    uint8_t raw[5];
    uint8_t status = DHT_TIMEOUT;
    if (count == 41) status = DHT11_Decode((const uint32_t *)highs,
                                           SystemCoreClock / 1000000U, raw);
    if (status != DHT_OK) {
        /* A delayed main loop alone is not proof of a halt. Record attachment
           separately; pause classification uses hardware timer/DWT difference. */
        if (debug_halt_seen) { status = DHT_DEBUG_PAUSE; ++dht11.debug_pause_failures; }
        ++dht11.failures;
        if (CoreDebug->DHCSR & CoreDebug_DHCSR_C_DEBUGEN_Msk)
            ++dht11.failures_debug_attached;
        else ++dht11.failures_standalone;
    } else {
        for (unsigned i = 0; i < 5; ++i) dht11.raw[i] = raw[i];
        dht11.valid = 1;
        ++dht11.successes;
    }
    dht11.status = status;
    finished_at = HAL_GetTick();
    phase = 0;
}

