/* Host test of the actual application header, with mocked hardware only. */
#include <stdint.h>
#ifdef EMULATED_TEST
#define assert(condition) do { if (!(condition)) return __LINE__; } while (0)
#define printf(...) ((void)0)
#else
#include <stdio.h>
#include <assert.h>
#endif
typedef enum { GPIO_PIN_RESET, GPIO_PIN_SET } GPIO_PinState;
typedef struct { int Instance; } TIM_HandleTypeDef;
#define TIM6 6
#define TIM_CHANNEL_1 0
#define KEY_Pin 1
#define KEY_GPIO_Port 0
static TIM_HandleTypeDef htim10 = {10}, tick_timer = {TIM6};
static GPIO_PinState input = GPIO_PIN_SET;
static uint16_t compare;
#define __HAL_TIM_SET_COMPARE(h,c,v) ((void)(h), (void)(c), compare=(v))
static uint32_t __get_PRIMASK(void) { return 0; }
static void __disable_irq(void) {}
static void __set_PRIMASK(uint32_t x) { (void)x; }
static GPIO_PinState HAL_GPIO_ReadPin(int port,int pin) { (void)port;(void)pin;return input; }
#include "../Core/Inc/led_app.h"
static void run(uint32_t n)
{
  while(n--) { HAL_TIM_PeriodElapsedCallback(&tick_timer); App_Task(); }
}
static void edge(void) { input=GPIO_PIN_RESET; HAL_GPIO_EXTI_Callback(KEY_Pin); }
int main(void)
{
  uint32_t i, start;
  App_Init();
  if (FIXED_DUTY_TEST)
  {
    assert(compare==FIXED_CCR1);
    run(20);edge();run(30);input=GPIO_PIN_SET;run(20);edge();run(10000);
    assert(compare==FIXED_CCR1 && g_ccr==FIXED_CCR1 && g_press_count==0);
    return 0;
  }
  assert(g_mode==0 && compare==800);
  edge(); run(100); assert(g_press_count==0); /* held during boot */
  input=GPIO_PIN_SET;run(20);
  edge();run(10);input=GPIO_PIN_SET;run(1);edge();run(19);
  assert(g_press_count==0);
  run(1);assert(g_mode==1 && g_press_count==1 && compare==800);
  run(499);assert(compare==800);run(1);assert(compare==0);
  run(500);assert(compare==800 && g_press_count==1);
  input=GPIO_PIN_SET;run(19);edge();run(30);assert(g_press_count==1);
  input=GPIO_PIN_SET;run(20);edge();run(20);
  assert(g_mode==2 && compare==0 && g_direction==1);
  start=g_app_ms;
  for(i=1;i<=200;i++) { run(BREATH_UPDATE_MS);assert(compare==i*4); }
  assert(g_direction==-1 && g_app_ms-start==BREATH_PERIOD_SECONDS*500U);
  for(i=1;i<=200;i++) { run(BREATH_UPDATE_MS);assert(compare==800-i*4); }
  assert(compare==0 && g_direction==1 && g_app_ms-start==BREATH_PERIOD_SECONDS*1000U);
  input=GPIO_PIN_SET;run(20);edge();run(20);assert(g_mode==0 && compare==800);
  input=GPIO_PIN_SET;run(20);edge();run(10);
  g_app_ms+=100;App_Task();run(18);assert(g_press_count==3);
  run(1);assert(g_press_count==4 && g_missed_samples==99);
  /* Tick rollover and effect catch-up preserve unsigned-time semantics. */
  g_app_ms=UINT32_MAX-10;last_sample_ms=g_app_ms;
  LED_EnterMode(2,g_app_ms);run(BREATH_UPDATE_MS*400U);
  assert(compare==0 && g_direction==1);
  g_app_ms+=BREATH_UPDATE_MS*250U;App_Task();assert(compare==600 && g_direction==-1);
  printf("PASS %ds: boot, debounce, hold/release, mode cycle, blink, both ramps, missed samples, wraparound\n",BREATH_PERIOD_SECONDS);
  return 0;
}
