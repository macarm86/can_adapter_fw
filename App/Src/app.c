/**
 * @file    app.c
 * @brief   Application entry point.
 */
#include "app.h"
#include "led.h"

#include "FreeRTOS.h"
#include "task.h"

#define APP_LED_ON_MS       500U
#define APP_LED_OFF_MS      500U
#define APP_LED_POLL_MS     10U

void app_task(void *argument)
{
    (void)argument;

    led_init();
    led_blink(APP_LED_ON_MS, APP_LED_OFF_MS);

    for (;;) {
        led_process();
        vTaskDelay(pdMS_TO_TICKS(APP_LED_POLL_MS));
    }
}
