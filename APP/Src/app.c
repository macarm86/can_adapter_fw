/**
 * @file    app.c
 * @brief   Application logic.
 */
#include "app.h"
#include "led.h"

#define APP_LED_ON_MS   500U
#define APP_LED_OFF_MS  500U

void app_init(void)
{
    led_init();
    led_blink(APP_LED_ON_MS, APP_LED_OFF_MS);
}

void app_process(void)
{
    led_process();
}
