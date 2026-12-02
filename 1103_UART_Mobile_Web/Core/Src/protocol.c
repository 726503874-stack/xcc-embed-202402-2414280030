#include "protocol.h"
#include "clock.h"
#include "main.h"
#include "usart.h"
#include "tim.h"
#include <stdio.h>
#include <string.h>

#define RX_SIZE 512U
#define TX_SIZE 2048U
static uint8_t rx_queue[RX_SIZE], tx_queue[TX_SIZE], packet[7], packet_used;
static volatile uint16_t rx_head, rx_tail, tx_head, tx_tail;
static volatile uint8_t pending_uart_error;
volatile ProtocolStats protocol_stats;

/* Called only by main. Enqueue a complete ASCII CRLF line atomically w.r.t.
   the ISR consumer; never wait for a cable, PC, HTTP request or TX completion. */
uint8_t Protocol_SendLine(const char *line)
{
    size_t length = strlen(line);
    uint16_t head = tx_head;
    uint16_t free_bytes = (tx_tail - head - 1U) & (TX_SIZE - 1U);
    if (length + 2U > free_bytes) {
        ++protocol_stats.tx_overflows;
        return 0;
    }
    for (size_t i = 0; i < length; ++i) {
        tx_queue[head] = (uint8_t)line[i];
        head = (head + 1U) & (TX_SIZE - 1U);
    }
    tx_queue[head] = '\r'; head = (head + 1U) & (TX_SIZE - 1U);
    tx_queue[head] = '\n'; head = (head + 1U) & (TX_SIZE - 1U);
    __DMB();
    tx_head = head;
    USART1->CR1 |= USART_CR1_TXEIE;
    return 1;
}

void Protocol_Init(void)
{
    rx_head = rx_tail = tx_head = tx_tail = 0;
    packet_used = pending_uart_error = 0;
    protocol_stats = (ProtocolStats){0};
    __HAL_UART_CLEAR_OREFLAG(&huart1);
    USART1->CR3 |= USART_CR3_EIE;
    USART1->CR1 |= USART_CR1_RXNEIE;
}

void Protocol_UART_IRQHandler(void)
{
    uint32_t status = USART1->SR;
    if (status & (USART_SR_RXNE | USART_SR_ORE | USART_SR_FE | USART_SR_NE | USART_SR_PE)) {
        uint8_t byte = (uint8_t)USART1->DR;
        if (status & (USART_SR_ORE | USART_SR_FE | USART_SR_NE | USART_SR_PE)) {
            ++protocol_stats.uart_errors;
            pending_uart_error |= 1;
        } else if (status & USART_SR_RXNE) {
            uint16_t next = (rx_head + 1U) & (RX_SIZE - 1U);
            ++protocol_stats.received;
            if (next == rx_tail) {
                ++protocol_stats.rx_overflows;
                pending_uart_error |= 2;
            } else {
                rx_queue[rx_head] = byte;
                __DMB();
                rx_head = next;
            }
        }
    }
    if ((USART1->CR1 & USART_CR1_TXEIE) && (USART1->SR & USART_SR_TXE)) {
        if (tx_tail != tx_head) {
            USART1->DR = tx_queue[tx_tail];
            tx_tail = (tx_tail + 1U) & (TX_SIZE - 1U);
        } else USART1->CR1 &= ~USART_CR1_TXEIE;
    }
}

uint8_t Protocol_ParseByte(uint8_t byte)
{
    /* After a detected lost byte only FF fill can restore a known boundary.
       FF is not a command/header: seven fill bytes form an invalid packet. */
    if (protocol_stats.alignment_lost && byte != 0xff) {
        packet_used = 0;
        return 0;
    }
    packet[packet_used++] = byte;
    if (packet_used != 7) return 0;
    packet_used = 0;
    AppDateTime value = {(uint16_t)(2000U + packet[0]),
        packet[1], packet[2], packet[3], packet[4], packet[5], packet[6]};
    if (!Clock_Valid(&value)) {
        ++protocol_stats.rejected;
        protocol_stats.alignment_lost = 0;
        Protocol_SendLine("ERR,TIME,INVALID_DATE");
        return 0;
    }
    uint32_t saved = __get_PRIMASK();
    __disable_irq();
    Clock_Set(&value);
    __HAL_TIM_SET_COUNTER(&htim6, 0);
    __HAL_TIM_CLEAR_FLAG(&htim6, TIM_FLAG_UPDATE);
    HAL_NVIC_ClearPendingIRQ(TIM6_DAC_IRQn);
    __set_PRIMASK(saved);
    ++protocol_stats.accepted;
    char response[64];
    snprintf(response, sizeof response, "TIME,%04u-%02u-%02u,%u,%02u:%02u:%02u",
             value.year, value.month, value.day, value.weekday,
             value.hour, value.minute, value.second);
    Protocol_SendLine(response);
    return 1;
}

void Protocol_Task(void)
{
    if (pending_uart_error) {
        uint32_t saved = __get_PRIMASK();
        __disable_irq();
        uint8_t error = pending_uart_error;
        pending_uart_error = 0;
        rx_tail = rx_head;
        packet_used = 0;
        protocol_stats.alignment_lost = 1;
        __set_PRIMASK(saved);
        Protocol_SendLine(error & 2 ? "ERR,UART,OVERFLOW" : "ERR,UART,HARDWARE");
    }
    while (rx_tail != rx_head && !pending_uart_error) {
        uint8_t byte = rx_queue[rx_tail];
        rx_tail = (rx_tail + 1U) & (RX_SIZE - 1U);
        char ack[32];
        ++protocol_stats.acknowledged;
        snprintf(ack, sizeof ack, "ACK,%lu", (unsigned long)protocol_stats.acknowledged);
        Protocol_SendLine(ack);
        Protocol_ParseByte(byte);
    }
}

void Protocol_ReportSensor(const DHT11_State *sensor)
{
    char line[112];
    if (sensor->status == DHT_OK && sensor->valid) {
        AppDateTime time;
        Clock_Get(&time);
        /* No float printf/MicroLIB dependency; raw DHT11 tenths are retained. */
        snprintf(line, sizeof line,
            "ENV,%lu,%s%u.%u,%u.%u,%04u-%02u-%02u,%u,%02u:%02u:%02u",
            (unsigned long)sensor->attempts, sensor->raw[2] & 0x80 ? "-" : "",
            sensor->raw[2] & 0x7f, sensor->raw[3], sensor->raw[0], sensor->raw[1],
            time.year, time.month, time.day, time.weekday,
            time.hour, time.minute, time.second);
    } else {
        static const char *errors[] = {"WAITING", "OK", "TIMEOUT", "PULSE", "CHECKSUM", "DEBUG_PAUSE"};
        uint8_t status = sensor->status <= DHT_DEBUG_PAUSE ? sensor->status : DHT_TIMEOUT;
        snprintf(line, sizeof line, "ERR,DHT11,%lu,%s",
                 (unsigned long)sensor->attempts, errors[status]);
    }
    Protocol_SendLine(line);
}

