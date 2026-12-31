/**
 * @file    fault.c
 * @brief   Fatal error handling: stop the system and show it on the LED.
 */
#include "fault.h"
#include "main.h"

#define FAULT_BLINK_HZ  10U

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

    /* Interrupts are off, so time the blink with the CPU cycle counter. */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    const uint32_t half_period = SystemCoreClock / (2U * FAULT_BLINK_HZ);

    for (;;) {
        HAL_GPIO_TogglePin(LED_GREEN_GPIO_Port, LED_GREEN_Pin);
        const uint32_t start = DWT->CYCCNT;
        while ((DWT->CYCCNT - start) < half_period) {
        }
    }
}
