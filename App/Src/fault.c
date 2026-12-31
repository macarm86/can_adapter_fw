/**
 * @file    fault.c
 * @brief   Fatal error handling: stop the system and show it on the LED.
 */
#include "fault.h"
#include "main.h"

/* Busy-wait iterations for about 100 ms at 160 MHz; the exact rate does not matter. */
#define FAULT_BLINK_LOOPS  (SystemCoreClock / 40U)

void fault_halt(void)
{
    __disable_irq();

    /* The fault may happen before MX_GPIO_Init(), so set the pin up here. */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    GPIO_InitTypeDef gpio = {
        .Pin   = LED_GREEN_Pin,
        .Mode  = GPIO_MODE_OUTPUT_PP,
        .Pull  = GPIO_NOPULL,
        .Speed = GPIO_SPEED_FREQ_LOW,
    };
    HAL_GPIO_Init(LED_GREEN_GPIO_Port, &gpio);

    for (;;) {
        HAL_GPIO_TogglePin(LED_GREEN_GPIO_Port, LED_GREEN_Pin);
        for (volatile uint32_t i = 0U; i < FAULT_BLINK_LOOPS; i++) {
        }
    }
}
