#ifndef APP_DHT11_H
#define APP_DHT11_H
#include <stdint.h>
typedef enum {
    DHT_WAITING, DHT_OK, DHT_TIMEOUT, DHT_PULSE_ERROR,
    DHT_CHECKSUM_ERROR, DHT_DEBUG_PAUSE
} DHTStatus;
typedef struct {
    uint32_t attempts, successes, failures;
    uint32_t debug_pause_failures, failures_debug_attached, failures_standalone;
    uint8_t raw[5], valid, status;
} DHT11_State;
extern volatile DHT11_State dht11;
void DHT11_Init(void);
void DHT11_Task(void);
void DHT11_EdgeIRQ(void);
uint8_t DHT11_Capturing(void);
uint8_t DHT11_Decode(const uint32_t *high_cycles, uint32_t cycles_per_us, uint8_t *raw);
#endif

