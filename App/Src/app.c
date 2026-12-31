/**
 * @file    app.c
 * @brief   Application entry point.
 */
#include "app.h"
#include "battery.h"
#include "can.h"
#include "console.h"
#include "led.h"
#include "main.h"
#include "node.h"

#include "FreeRTOS.h"
#include "task.h"

#ifdef FW_CAN_SELFTEST
#include "can_selftest.h"
#endif

#define APP_POLL_MS  10U

static void show_can_state(can_state_t state)
{
    switch (state) {
    case CAN_STATE_ACTIVE:
        led_blink(500U, 500U);
        break;
    case CAN_STATE_ERROR:
        led_blink(200U, 200U);
        break;
    case CAN_STATE_IDLE:
    default:
        led_blink(50U, 1950U);
        break;
    }
}

void app_task(void *argument)
{
    (void)argument;

    led_init();

#ifdef FW_CAN_SELFTEST
    can_selftest_run();
#else
    if (!can_init(CAN_MODE_NORMAL)) {
        Error_Handler();
    }
#endif
    if (!battery_init() || !node_start() || !console_start()) {
        Error_Handler();
    }

    can_state_t state = can_get_state();
    show_can_state(state);

    for (;;) {
        can_process();

        can_state_t new_state = can_get_state();
        if (new_state != state) {
            state = new_state;
            show_can_state(state);
        }
        led_process();
        vTaskDelay(pdMS_TO_TICKS(APP_POLL_MS));
    }
}
