/**
 * @file    can.c
 * @brief   CAN driver over the HAL FDCAN: classic CAN, 29-bit data frames.
 */
#include "can.h"

#include <string.h>

#include "fdcan.h"
#include "queue.h"
#include "task.h"

#define CAN_RX_QUEUE_LEN        32U
#define CAN_TX_QUEUE_LEN        16U
#define CAN_HW_TX_FIFO_LEN      3U

#define CAN_TX_TIMEOUT          pdMS_TO_TICKS(200U)
#define CAN_BUS_OFF_RETRY       pdMS_TO_TICKS(100U)
#define CAN_STATE_HOLD          pdMS_TO_TICKS(2000U)

#define CAN_LEC_NO_CHANGE       7U

static QueueHandle_t rx_queue;
static QueueHandle_t tx_queue;

/* Everything below is shared with the interrupt. */
static volatile can_stats_t stats;
static volatile uint32_t    hw_tx_pending;      /* frames given to the hardware FIFO */
static volatile TickType_t  tx_progress_tick;   /* last time the hardware FIFO moved */
static volatile TickType_t  traffic_tick;
static volatile bool        traffic_seen;

/* Used by can_process() only. */
static TickType_t restart_tick;

/* Shared with can_get_state(). */
static volatile TickType_t error_tick;
static volatile bool       error_seen;

static void note_traffic(TickType_t now)
{
    traffic_tick = now;
    traffic_seen = true;
}

/* Count finished frames and refill the hardware FIFO.
 * Runs in the FDCAN interrupt or inside a critical section. */
static void tx_pump(TickType_t now, BaseType_t *woken)
{
    uint32_t in_fifo = CAN_HW_TX_FIFO_LEN - HAL_FDCAN_GetTxFifoFreeLevel(&hfdcan1);

    if (hw_tx_pending > in_fifo) {
        stats.tx_frames += hw_tx_pending - in_fifo;
        hw_tx_pending    = in_fifo;
        tx_progress_tick = now;
        note_traffic(now);
    }

    can_frame_t frame;
    while ((hw_tx_pending < CAN_HW_TX_FIFO_LEN) &&
           (xQueueReceiveFromISR(tx_queue, &frame, woken) == pdTRUE)) {
        const FDCAN_TxHeaderTypeDef header = {
            .Identifier          = frame.id,
            .IdType              = FDCAN_EXTENDED_ID,
            .TxFrameType         = FDCAN_DATA_FRAME,
            .DataLength          = frame.len,   /* equals FDCAN_DLC_BYTES_x for 0..8 */
            .ErrorStateIndicator = FDCAN_ESI_ACTIVE,
            .BitRateSwitch       = FDCAN_BRS_OFF,
            .FDFormat            = FDCAN_CLASSIC_CAN,
            .TxEventFifoControl  = FDCAN_NO_TX_EVENTS,
        };
        if (HAL_FDCAN_AddMessageToTxFifoQ(&hfdcan1, &header, frame.data) != HAL_OK) {
            stats.tx_dropped++;
            break;
        }
        if (hw_tx_pending == 0U) {
            tx_progress_tick = now;     /* the timeout starts with the first frame */
        }
        hw_tx_pending++;
    }
}

/* Stopping and starting the peripheral clears its FIFOs and leaves bus-off.
 * The scheduler is suspended rather than interrupts disabled, because the HAL
 * timeouts need the TIM6 tick. */
static void restart(TickType_t now)
{
    vTaskSuspendAll();
    HAL_NVIC_DisableIRQ(FDCAN1_IT0_IRQn);

    stats.tx_dropped += hw_tx_pending + (uint32_t)uxQueueMessagesWaiting(tx_queue);
    hw_tx_pending = 0U;
    (void)xQueueReset(tx_queue);

    if ((HAL_FDCAN_Stop(&hfdcan1) != HAL_OK) || (HAL_FDCAN_Start(&hfdcan1) != HAL_OK)) {
        Error_Handler();
    }
    restart_tick = now;

    HAL_NVIC_EnableIRQ(FDCAN1_IT0_IRQn);
    (void)xTaskResumeAll();
}

static bool hw_start(can_mode_t mode)
{
    if ((hfdcan1.State == HAL_FDCAN_STATE_BUSY) && (HAL_FDCAN_Stop(&hfdcan1) != HAL_OK)) {
        return false;
    }

    hfdcan1.Init.Mode = (mode == CAN_MODE_LOOPBACK) ? FDCAN_MODE_INTERNAL_LOOPBACK
                                                    : FDCAN_MODE_NORMAL;
    if (HAL_FDCAN_Init(&hfdcan1) != HAL_OK) {
        return false;
    }

    /* A zero mask accepts every extended ID. DroneCAN needs nearly all of them,
     * and the unwanted ones are cheap to drop in software. */
    const FDCAN_FilterTypeDef filter = {
        .IdType       = FDCAN_EXTENDED_ID,
        .FilterIndex  = 0U,
        .FilterType   = FDCAN_FILTER_MASK,
        .FilterConfig = FDCAN_FILTER_TO_RXFIFO0,
        .FilterID1    = 0U,
        .FilterID2    = 0U,
    };
    return (HAL_FDCAN_ConfigFilter(&hfdcan1, &filter) == HAL_OK) &&
           (HAL_FDCAN_ConfigGlobalFilter(&hfdcan1, FDCAN_REJECT, FDCAN_REJECT,
                                         FDCAN_REJECT_REMOTE, FDCAN_REJECT_REMOTE) == HAL_OK) &&
           (HAL_FDCAN_ActivateNotification(&hfdcan1,
                                           FDCAN_IT_RX_FIFO0_NEW_MESSAGE |
                                           FDCAN_IT_RX_FIFO0_MESSAGE_LOST |
                                           FDCAN_IT_TX_COMPLETE,
                                           FDCAN_TX_BUFFER0 | FDCAN_TX_BUFFER1 |
                                           FDCAN_TX_BUFFER2) == HAL_OK) &&
           (HAL_FDCAN_Start(&hfdcan1) == HAL_OK);
}

bool can_init(can_mode_t mode)
{
    if (rx_queue == NULL) {
        rx_queue = xQueueCreate(CAN_RX_QUEUE_LEN, sizeof(can_frame_t));
        tx_queue = xQueueCreate(CAN_TX_QUEUE_LEN, sizeof(can_frame_t));
        if ((rx_queue == NULL) || (tx_queue == NULL)) {
            return false;
        }
    }

    HAL_NVIC_DisableIRQ(FDCAN1_IT0_IRQn);
    (void)xQueueReset(rx_queue);
    (void)xQueueReset(tx_queue);
    memset((void *)&stats, 0, sizeof(stats));
    hw_tx_pending = 0U;
    traffic_seen  = false;
    error_seen    = false;
    restart_tick  = xTaskGetTickCount();
    bool ok = hw_start(mode);
    HAL_NVIC_EnableIRQ(FDCAN1_IT0_IRQn);
    return ok;
}

bool can_send(const can_frame_t *frame, TickType_t timeout)
{
    if ((frame->id > 0x1FFFFFFFU) || (frame->len > 8U)) {
        return false;
    }

    if (xQueueSend(tx_queue, frame, timeout) != pdTRUE) {
        taskENTER_CRITICAL();
        stats.tx_rejected++;
        taskEXIT_CRITICAL();
        return false;
    }

    BaseType_t woken = pdFALSE;
    taskENTER_CRITICAL();
    tx_pump(xTaskGetTickCount(), &woken);
    taskEXIT_CRITICAL();
    portYIELD_FROM_ISR(woken);
    return true;
}

bool can_receive(can_frame_t *frame, TickType_t timeout)
{
    return xQueueReceive(rx_queue, frame, timeout) == pdTRUE;
}

void can_process(void)
{
    FDCAN_ProtocolStatusTypeDef status;
    FDCAN_ErrorCountersTypeDef  counters;
    (void)HAL_FDCAN_GetProtocolStatus(&hfdcan1, &status);
    (void)HAL_FDCAN_GetErrorCounters(&hfdcan1, &counters);

    taskENTER_CRITICAL();
    TickType_t now = xTaskGetTickCount();
    bool tx_stalled = (hw_tx_pending > 0U) && ((now - tx_progress_tick) >= CAN_TX_TIMEOUT);
    stats.tec = (uint8_t)counters.TxErrorCnt;
    stats.rec = (uint8_t)counters.RxErrorCnt;
    if ((status.LastErrorCode != 0U) && (status.LastErrorCode != CAN_LEC_NO_CHANGE)) {
        stats.last_error = (uint8_t)status.LastErrorCode;
    }
    taskEXIT_CRITICAL();

    if ((status.BusOff != 0U) || (status.ErrorPassive != 0U) || tx_stalled) {
        error_tick = now;
        error_seen = true;
    }

    if (status.BusOff != 0U) {
        if ((now - restart_tick) >= CAN_BUS_OFF_RETRY) {
            stats.bus_off++;
            restart(now);
        }
    } else if (tx_stalled) {
        /* Nobody acknowledges: drop the frames rather than send stale ones later. */
        stats.tx_timeouts++;
        restart(now);
    }
}

can_state_t can_get_state(void)
{
    can_state_t state = CAN_STATE_IDLE;

    taskENTER_CRITICAL();
    TickType_t now = xTaskGetTickCount();
    if (error_seen && ((now - error_tick) < CAN_STATE_HOLD)) {
        state = CAN_STATE_ERROR;
    } else {
        error_seen = false;
        if (traffic_seen && ((now - traffic_tick) < CAN_STATE_HOLD)) {
            state = CAN_STATE_ACTIVE;
        } else {
            traffic_seen = false;
        }
    }
    taskEXIT_CRITICAL();
    return state;
}

void can_get_stats(can_stats_t *out)
{
    taskENTER_CRITICAL();
    *out = stats;
    taskEXIT_CRITICAL();
}

/* HAL callbacks, called from FDCAN1_IT0_IRQHandler() ------------------------*/

void HAL_FDCAN_RxFifo0Callback(FDCAN_HandleTypeDef *hfdcan, uint32_t RxFifo0ITs)
{
    BaseType_t woken = pdFALSE;

    if ((RxFifo0ITs & FDCAN_IT_RX_FIFO0_MESSAGE_LOST) != 0U) {
        stats.rx_hw_lost++;
    }

    while (HAL_FDCAN_GetRxFifoFillLevel(hfdcan, FDCAN_RX_FIFO0) > 0U) {
        FDCAN_RxHeaderTypeDef header;
        uint8_t data[64];   /* the HAL copies as many bytes as the DLC says */
        if (HAL_FDCAN_GetRxMessage(hfdcan, FDCAN_RX_FIFO0, &header, data) != HAL_OK) {
            break;
        }

        can_frame_t frame = {
            .id  = header.Identifier,
            /* Classic CAN allows DLC 9..15, which also means 8 bytes */
            .len = (header.DataLength > 8U) ? 8U : (uint8_t)header.DataLength,
        };
        memcpy(frame.data, data, frame.len);

        stats.rx_frames++;
        note_traffic(xTaskGetTickCountFromISR());
        if (xQueueSendFromISR(rx_queue, &frame, &woken) != pdTRUE) {
            stats.rx_dropped++;
        }
    }
    portYIELD_FROM_ISR(woken);
}

void HAL_FDCAN_TxBufferCompleteCallback(FDCAN_HandleTypeDef *hfdcan, uint32_t BufferIndexes)
{
    (void)hfdcan;
    (void)BufferIndexes;

    BaseType_t woken = pdFALSE;
    tx_pump(xTaskGetTickCountFromISR(), &woken);
    portYIELD_FROM_ISR(woken);
}
