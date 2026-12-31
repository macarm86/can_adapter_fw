/**
 * @file    fault.h
 * @brief   Fatal error handling: stop the system and show it on the LED.
 */
#ifndef FAULT_H
#define FAULT_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Disable interrupts and blink the status LED fast forever.
 *
 * Safe to call from any context, including fault handlers and before the
 * GPIO or the scheduler are initialised. Called from Error_Handler(),
 * HardFault_Handler() and the FreeRTOS stack overflow and malloc failed hooks.
 */
void fault_halt(void) __attribute__((noreturn));

#ifdef __cplusplus
}
#endif

#endif /* FAULT_H */
