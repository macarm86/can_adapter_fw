/**
 * @file    led.c
 * @brief   Status LED driver with non-blocking blink.
 */
#include "led.h"
#include "main.h"

/* LED is wired to +3V3 through R9, cathode to PA15 -> active-low. */
#define LED_LEVEL_ON   GPIO_PIN_RESET
#define LED_LEVEL_OFF  GPIO_PIN_SET

typedef struct {
    led_mode_t mode;
    bool       is_on;
    uint32_t   on_ms;
    uint32_t   off_ms;
    uint32_t   last_change;
} led_ctx_t;

static led_ctx_t led;

static void led_write(bool on)
{
    HAL_GPIO_WritePin(LED_GREEN_GPIO_Port, LED_GREEN_Pin, on ? LED_LEVEL_ON : LED_LEVEL_OFF);
    led.is_on = on;
}

void led_init(void)
{
    led.mode        = LED_MODE_OFF;
    led.on_ms       = 0U;
    led.off_ms      = 0U;
    led.last_change = HAL_GetTick();
    led_write(false);
}

void led_on(void)
{
    led.mode = LED_MODE_ON;
    led_write(true);
}

void led_off(void)
{
    led.mode = LED_MODE_OFF;
    led_write(false);
}

void led_toggle(void)
{
    led_write(!led.is_on);
    led.mode = led.is_on ? LED_MODE_ON : LED_MODE_OFF;
}

bool led_is_on(void)
{
    return led.is_on;
}

void led_blink(uint32_t on_ms, uint32_t off_ms)
{
    if ((on_ms == 0U) || (off_ms == 0U)) {
        return;
    }
    led.on_ms       = on_ms;
    led.off_ms      = off_ms;
    led.mode        = LED_MODE_BLINK;
    led.last_change = HAL_GetTick();
    led_write(true);
}

led_mode_t led_get_mode(void)
{
    return led.mode;
}

void led_process(void)
{
    if (led.mode != LED_MODE_BLINK) {
        return;
    }

    uint32_t now      = HAL_GetTick();
    uint32_t interval = led.is_on ? led.on_ms : led.off_ms;

    /* Unsigned subtraction handles the 32-bit tick wrap-around. */
    if ((now - led.last_change) >= interval) {
        led.last_change += interval;   /* keep the period stable, no drift */
        if ((now - led.last_change) >= interval) {
            led.last_change = now;     /* we fell far behind: resync */
        }
        led_write(!led.is_on);
    }
}
