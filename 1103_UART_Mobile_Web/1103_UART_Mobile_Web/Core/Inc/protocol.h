#ifndef APP_PROTOCOL_H
#define APP_PROTOCOL_H
#include <stdint.h>
#include "dht11.h"
typedef struct {
    uint32_t received, acknowledged, accepted, rejected;
    uint32_t rx_overflows, tx_overflows, uart_errors;
    uint8_t alignment_lost;
} ProtocolStats;
extern volatile ProtocolStats protocol_stats;
void Protocol_Init(void);
void Protocol_Task(void);
void Protocol_UART_IRQHandler(void);
uint8_t Protocol_ParseByte(uint8_t byte);
uint8_t Protocol_SendLine(const char *line);
void Protocol_ReportSensor(const DHT11_State *sensor);
#endif

