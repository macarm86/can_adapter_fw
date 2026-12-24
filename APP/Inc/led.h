/**
 * @file    led.h
 * @brief   Status LED driver with non-blocking blink.
 *
 * Hardware (mcu.kicad_sch): +3V3 -> R9 (1k) -> D6 (green) -> PA15.
 * The LED is active-low: PA15 = 0 -> LED on, PA15 = 1 -> LED off.
 */
#ifndef LED_H
#define LED_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    LED_MODE_OFF = 0,
    LED_MODE_ON,
    LED_MODE_BLINK,
} led_mode_t;

/** Initialise the LED state (GPIO itself is configured by MX_GPIO_Init). LED starts off. */
void led_init(void);

/** Turn LED on/off and stop blinking. */
void led_on(void);
void led_off(void);
void led_toggle(void);
bool led_is_on(void);

/**
 * Start blinking.
 * @param on_ms   time the LED is on, ms (must be > 0)
 * @param off_ms  time the LED is off, ms (must be > 0)
 */
void led_blink(uint32_t on_ms, uint32_t off_ms);

led_mode_t led_get_mode(void);

/** Must be called periodically from the main loop. Non-blocking. */
void led_process(void);

#ifdef __cplusplus
}
#endif

#endif /* LED_H */
