#ifndef EG800K_VS2_H
#define EG800K_VS2_H

#include <stdio.h>
#include <string.h>
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#define SAFE_FREE(p)  do { if ((p) != NULL) { free(p); (p) = NULL; } } while (0)
#define BUF_CMD (256)
#define ERROR_NODATA -440
#define ERROR_UART -404
#define SUCCESS 200

#define UART_BAUDRATE 115200
#define UART_TX_PIN 21
#define UART_RX_PIN 20
#define UART_NUM UART_NUM_0
#define UART_DATA_BITS UART_DATA_8_BITS
#define UART_PARITY UART_PARITY_DISABLE
#define UART_STOP_BITS UART_STOP_BITS_1
#define UART_FLOW_CTRL UART_HW_FLOWCTRL_DISABLE
#define TX_BUF_SIZE 1024
#define RX_BUF_SIZE 1024
#define PATTERN_QUEUE_SIZE 20

typedef struct {
	uart_port_t uart_num; 
	int baud_rate;
	int tx_pin;
	int rx_pin;
	uart_word_length_t data_bits;
	uart_parity_t parity; 
	uart_stop_bits_t stop_bits; 
	uart_hw_flowcontrol_t flow_ctrl;
	int tx_buffer_size;
	int rx_buffer_size;
	int pattern_queue_size;
	char pattern_char;
#if SOC_UART_SUPPORT_REF_TICK
	bool use_ref_tick;
#endif
} uart_cfg_n;

#if SOC_UART_SUPPORT_REF_TICK
#define UART_DEFAULT_CONFIG {               \
    .uart_num           = UART_NUM,         \
    .baud_rate          = UART_BAUDRATE,    \
    .tx_pin             = UART_TX_PIN,      \
    .rx_pin             = UART_RX_PIN,      \
    .data_bits          = UART_DATA_BITS,   \
    .parity             = UART_PARITY,      \
    .stop_bits          = UART_STOP_BITS,   \
    .flow_ctrl          = UART_FLOW_CTRL,   \
    .tx_buffer_size     = TX_BUF_SIZE,      \
    .rx_buffer_size     = RX_BUF_SIZE,      \
    .pattern_queue_size = PATTERN_QUEUE_SIZE, \
    .pattern_char       = 0,                \
    .use_ref_tick       = false             \
}
#else
#define UART_DEFAULT_CONFIG {               \
    .uart_num           = UART_NUM,         \
    .baud_rate          = UART_BAUDRATE,    \
    .tx_pin             = UART_TX_PIN,      \
    .rx_pin             = UART_RX_PIN,      \
    .data_bits          = UART_DATA_BITS,   \
    .parity             = UART_PARITY,      \
    .stop_bits          = UART_STOP_BITS,   \
    .flow_ctrl          = UART_FLOW_CTRL,   \
    .tx_buffer_size     = TX_BUF_SIZE,      \
    .rx_buffer_size     = RX_BUF_SIZE,      \
    .pattern_queue_size = PATTERN_QUEUE_SIZE, \
    .pattern_char       = 0                 \
}
#endif
esp_err_t init_uart(const uart_cfg_n *cfg);

void disconnect_uarts();
bool uart_send_char(char c);
int uart_send_link(const char* c, uint16_t length);
char* uart_send_cmd(const char* cmd, uint32_t timeout_ms);
void send_and_print(const char* cmd, uint32_t timeout_ms);
float convert_value(const char* coord, char direction);
bool parse_gps_data(const char* gps, float* lat, float* lon);



#endif