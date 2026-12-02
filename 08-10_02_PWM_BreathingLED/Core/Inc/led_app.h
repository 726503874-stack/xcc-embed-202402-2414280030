/* Application logic included in main.c USER CODE sections; no blocking waits. */
#ifndef LED_APP_H
#define LED_APP_H

/* Select 2 for the baseline, 4 for the verification version. */
#ifndef BREATH_PERIOD_SECONDS
#define BREATH_PERIOD_SECONDS 4
#endif
#if BREATH_PERIOD_SECONDS == 2
#define BREATH_UPDATE_MS 5U
#elif BREATH_PERIOD_SECONDS == 4
#define BREATH_UPDATE_MS 10U
#else
#error "BREATH_PERIOD_SECONDS must be 2 or 4"
#endif
#define BREATH_STEP 4U
#define PWM_MAX 800U
#define KEY_STABLE_MS 20U

/* Task 1: enable, choose 0/200/400/800, rebuild and download each time.
 * Disable after measurement to restore K1 and all three lighting modes. */
#ifndef FIXED_DUTY_TEST
#define FIXED_DUTY_TEST 0
#endif
#ifndef FIXED_CCR1
#define FIXED_CCR1 200U
#endif
#if FIXED_CCR1 != 0 && FIXED_CCR1 != 200 && FIXED_CCR1 != 400 && FIXED_CCR1 != 800
#error "FIXED_CCR1 must be 0, 200, 400 or 800"
#endif

volatile uint32_t g_app_ms = 0U;
volatile uint32_t g_press_count = 0U;
volatile uint32_t g_missed_samples = 0U;
volatile uint8_t g_mode = 0U; /* 0: steady, 1: blink, 2: breathe */
volatile uint16_t g_ccr = PWM_MAX;
volatile int8_t g_direction = 1;
static volatile uint8_t key_event = 0U;
static uint8_t key_armed = 0U, key_pending = 0U;
static uint32_t low_ms = 0U, high_ms = 0U;
static uint32_t last_sample_ms = 0U, effect_ms = 0U;

static void LED_Write(uint16_t value)
{
  g_ccr = value;
  __HAL_TIM_SET_COMPARE(&htim10, TIM_CHANNEL_1, value);
}

static void LED_EnterMode(uint8_t mode, uint32_t now)
{
  g_mode = mode;
  g_direction = 1;
  effect_ms = now;
  LED_Write(mode == 2U ? 0U : PWM_MAX);
}

void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
  if (pin == KEY_Pin) key_event = 1U;
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  if (htim->Instance == TIM6) ++g_app_ms;
}

static void Key_Sample(uint32_t now, uint32_t elapsed)
{
  uint8_t event;
  GPIO_PinState raw;
  uint32_t saved = __get_PRIMASK();
  __disable_irq();
  event = key_event;
  key_event = 0U;
  raw = HAL_GPIO_ReadPin(KEY_GPIO_Port, KEY_Pin);
  __set_PRIMASK(saved);

  /* Never fabricate historical samples after a debugger pause/slow loop. */
  if (elapsed != 1U)
  {
    low_ms = high_ms = 0U;
    g_missed_samples += elapsed - 1U;
  }
  if (event && key_armed) key_pending = 1U;
  if (raw == GPIO_PIN_RESET)
  {
    high_ms = 0U;
    if (key_armed && key_pending)
    {
      if (++low_ms >= KEY_STABLE_MS)
      {
        key_armed = key_pending = 0U;
        low_ms = 0U;
        ++g_press_count;
        LED_EnterMode((uint8_t)((g_mode + 1U) % 3U), now);
      }
    }
  }
  else
  {
    low_ms = 0U;
    if (high_ms < KEY_STABLE_MS) ++high_ms;
    if (high_ms >= KEY_STABLE_MS)
    {
      key_armed = 1U;
      key_pending = 0U;
    }
  }
}

static void LED_Task(uint32_t now)
{
  uint32_t steps, phase;
  if (g_mode == 1U)
  {
    steps = (uint32_t)(now - effect_ms) / 500U;
    if (steps != 0U)
    {
      effect_ms += steps * 500U;
      if (steps & 1U) LED_Write(g_ccr == 0U ? PWM_MAX : 0U);
    }
  }
  else if (g_mode == 2U)
  {
    steps = (uint32_t)(now - effect_ms) / BREATH_UPDATE_MS;
    if (steps != 0U)
    {
      effect_ms += steps * BREATH_UPDATE_MS;
      /* Triangle phase: no repeated endpoint, symmetric rising/falling. */
      phase = g_direction > 0 ? g_ccr : 2U * PWM_MAX - g_ccr;
      phase = (phase + (steps % 400U) * BREATH_STEP) % (2U * PWM_MAX);
      g_direction = phase < PWM_MAX ? 1 : -1;
      LED_Write((uint16_t)(phase <= PWM_MAX ? phase : 2U * PWM_MAX - phase));
    }
  }
}

static void App_Init(void)
{
  key_event = key_armed = key_pending = 0U;
  low_ms = high_ms = 0U;
  last_sample_ms = g_app_ms;
  LED_EnterMode(0U, last_sample_ms);
  if (FIXED_DUTY_TEST) LED_Write(FIXED_CCR1);
}

static void App_Task(void)
{
  uint32_t now = g_app_ms;
  uint32_t elapsed = (uint32_t)(now - last_sample_ms);
  if (elapsed == 0U) return;
  last_sample_ms = now;
  /* No effect or key action may overwrite the fixed measurement value. */
  if (FIXED_DUTY_TEST) return;
  Key_Sample(now, elapsed);
  LED_Task(now);
}
#endif
