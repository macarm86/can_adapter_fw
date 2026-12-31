/**
 * @file    uart.c
 * @brief   Interrupt-driven USART2 for the console.
 */
#include "uart.h"

#include "semphr.h"
#include "stream_buffer.h"
#include "usart.h"

#define UART_RX_BUFFER_SIZE  256U
#define UART_TX_TIMEOUT      pdMS_TO_TICKS(500U)

static StreamBufferHandle_t rx_buffer;
static SemaphoreHandle_t    tx_done;
static uint8_t              rx_byte;

bool uart_init(void)
{
    rx_buffer = xStreamBufferCreate(UART_RX_BUFFER_SIZE, 1U);
    tx_done   = xSemaphoreCreateBinary();
    if ((rx_buffer == NULL) || (tx_done == NULL)) {
        return false;
    }

    /* RX is on PA2 because of the pin swap. Without a pull-up it floats and
     * receives noise when nothing is connected. */
    GPIO_InitTypeDef gpio = {
        .Pin       = GPIO_PIN_2,
        .Mode      = GPIO_MODE_AF_PP,
        .Pull      = GPIO_PULLUP,
        .Speed     = GPIO_SPEED_FREQ_LOW,
        .Alternate = GPIO_AF7_USART2,
    };
    HAL_GPIO_Init(GPIOA, &gpio);

    return HAL_UART_Receive_IT(&huart2, &rx_byte, 1U) == HAL_OK;
}

bool uart_getc(char *c, TickType_t timeout)
{
    return xStreamBufferReceive(rx_buffer, c, 1U, timeout) == 1U;
}

void uart_write(const char *data, size_t len)
{
    if (len == 0U) {
        return;
    }
    (void)xSemaphoreTake(tx_done, 0U);
    if (HAL_UART_Transmit_IT(&huart2, (const uint8_t *)data, (uint16_t)len) != HAL_OK) {
        return;
    }
    if (xSemaphoreTake(tx_done, UART_TX_TIMEOUT) != pdTRUE) {
        (void)HAL_UART_AbortTransmit(&huart2);
    }
}

/* HAL callbacks, called from USART2_IRQHandler() ----------------------------*/

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    BaseType_t woken = pdFALSE;
    (void)xStreamBufferSendFromISR(rx_buffer, &rx_byte, 1U, &woken);
    (void)HAL_UART_Receive_IT(huart, &rx_byte, 1U);
    portYIELD_FROM_ISR(woken);
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    (void)huart;
    BaseType_t woken = pdFALSE;
    (void)xSemaphoreGiveFromISR(tx_done, &woken);
    portYIELD_FROM_ISR(woken);
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    /* The HAL stops receiving after an overrun. If it is still receiving,
     * this call does nothing. */
    (void)HAL_UART_Receive_IT(huart, &rx_byte, 1U);
}
