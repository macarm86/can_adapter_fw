/**
 * @file    console.h
 * @brief   Text console on USART2. Commands are described in docs/uart-console.md.
 */
#ifndef CONSOLE_H
#define CONSOLE_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Create the console task. Call after battery_init() and node_start(). */
bool console_start(void);

#ifdef __cplusplus
}
#endif

#endif /* CONSOLE_H */
