/**
 * @file    can.h
 * @brief   CAN driver over the HAL FDCAN: classic CAN, 29-bit data frames.
 *
 * Received frames go from the FDCAN interrupt to a queue. Sent frames go
 * through a queue to the 3-frame hardware FIFO, so the order is kept.
 */
#ifndef CAN_H
#define CAN_H

#include <stdbool.h>
#include <stdint.h>

#include "FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t id;        /* 29-bit identifier */
    uint8_t  len;       /* 0..8 */
    uint8_t  data[8];
} can_frame_t;

typedef enum {
    CAN_MODE_NORMAL = 0,
    CAN_MODE_LOOPBACK,  /* internal loopback, the bus is not touched */
} can_mode_t;

typedef enum {
    CAN_STATE_IDLE = 0, /* no traffic in the last 2 s */
    CAN_STATE_ACTIVE,
    CAN_STATE_ERROR,    /* error passive, bus-off or unacknowledged frames in the last 2 s */
} can_state_t;

typedef struct {
    uint32_t rx_frames;
    uint32_t rx_dropped;    /* receive queue was full */
    uint32_t rx_hw_lost;    /* times the hardware FIFO overflowed */
    uint32_t tx_frames;     /* acknowledged on the bus */
    uint32_t tx_rejected;   /* can_send() timed out on a full queue */
    uint32_t tx_dropped;    /* discarded on a transmit timeout or bus-off */
    uint32_t tx_timeouts;
    uint32_t bus_off;       /* bus-off recovery attempts */
    uint8_t  tec;           /* transmit error counter */
    uint8_t  rec;           /* receive error counter */
    uint8_t  last_error;    /* last LEC: 1 stuff, 2 form, 3 ack, 4 bit1, 5 bit0, 6 crc */
} can_stats_t;

/** Start CAN. Call from a task. Can be called again to change the mode. */
bool can_init(can_mode_t mode);

/** Queue a frame, waiting up to @p timeout for space. Task context only. */
bool can_send(const can_frame_t *frame, TickType_t timeout);

/** Get a received frame, waiting up to @p timeout. Task context only. */
bool can_receive(can_frame_t *frame, TickType_t timeout);

/** Bus-off recovery and transmit timeout. Call every 10 ms or so from one task. */
void can_process(void);

can_state_t can_get_state(void);
void can_get_stats(can_stats_t *stats);

#ifdef __cplusplus
}
#endif

#endif /* CAN_H */
