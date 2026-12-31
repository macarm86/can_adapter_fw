/**
 * @file    uart.h
 * @brief   Interrupt-driven USART2 for the console.
 */
#ifndef UART_H
#define UART_H

#include <stdbool.h>
#include <stddef.h>

#include "FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Start receiving. Call from a task. */
bool uart_init(void);

/** Get one received character, waiting up to @p timeout. One reader task only. */
bool uart_getc(char *c, TickType_t timeout);

/** Send and wait until it is sent. One writer task only. */
void uart_write(const char *data, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* UART_H */
