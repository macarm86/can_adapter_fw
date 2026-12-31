/**
 * @file    can_selftest.c
 * @brief   CAN driver test, built only with -DFW_CAN_SELFTEST=ON.
 *
 * 1. Internal loopback: frames of every length come back intact and in order.
 * 2. Normal mode, listen for 500 ms.
 * 3. If the bus is silent, send one frame. With no other node the expected
 *    result is an acknowledge error (last_error 3) and a transmit timeout. The
 *    controller compares every bit it sends with the bus, so an acknowledge
 *    error means that the transceiver works in both directions; a broken one
 *    gives a bit error (4 or 5).
 */
#include "can_selftest.h"

#include <string.h>

#include "can.h"
#include "task.h"

#define LOOPBACK_FRAMES  1000U
#define DONE_MAGIC       0x600DCAFEU

typedef struct {
    uint32_t    done;               /* DONE_MAGIC when finished */
    uint32_t    loopback_ok;        /* expected: LOOPBACK_FRAMES */
    uint32_t    loopback_bad;       /* expected: 0 */
    uint32_t    heard_frames;       /* frames from other nodes */
    uint32_t    stack_free_words;
    can_stats_t loopback;
    can_stats_t bus;
} can_selftest_result_t;

volatile can_selftest_result_t can_selftest_result;

static can_frame_t make_frame(uint32_t n)
{
    can_frame_t frame = {
        .id  = (n * 0x01234567U) & 0x1FFFFFFFU,
        .len = (uint8_t)(n % 9U),
    };
    for (uint8_t i = 0U; i < frame.len; i++) {
        frame.data[i] = (uint8_t)(n + (31U * i));
    }
    return frame;
}

static void check_loopback(uint32_t n)
{
    const can_frame_t expected = make_frame(n);
    can_frame_t frame;
    if (can_receive(&frame, pdMS_TO_TICKS(50U)) && (frame.id == expected.id) &&
        (frame.len == expected.len) && (memcmp(frame.data, expected.data, frame.len) == 0)) {
        can_selftest_result.loopback_ok++;
    } else {
        can_selftest_result.loopback_bad++;
    }
}

static void process_for(uint32_t ms)
{
    for (uint32_t t = 0U; t < ms; t += 10U) {
        can_process();
        vTaskDelay(pdMS_TO_TICKS(10U));
    }
}

void can_selftest_run(void)
{
    can_stats_t stats;

    /* Bursts of 10 are longer than the hardware FIFO, so both queues are used. */
    configASSERT(can_init(CAN_MODE_LOOPBACK));
    for (uint32_t n = 0U; n < LOOPBACK_FRAMES; n += 10U) {
        for (uint32_t i = 0U; i < 10U; i++) {
            const can_frame_t frame = make_frame(n + i);
            (void)can_send(&frame, pdMS_TO_TICKS(50U));
        }
        for (uint32_t i = 0U; i < 10U; i++) {
            check_loopback(n + i);
        }
        can_process();
    }
    can_get_stats(&stats);
    can_selftest_result.loopback = stats;

    configASSERT(can_init(CAN_MODE_NORMAL));
    process_for(500U);
    can_get_stats(&stats);
    can_selftest_result.heard_frames = stats.rx_frames;

    if (stats.rx_frames == 0U) {
        /* Lowest priority, so it does not get in the way of anything */
        const can_frame_t frame = { .id = 0x1FFFFF7DU, .len = 8U, .data = { 0x55U, 0xAAU } };
        (void)can_send(&frame, 0U);
        process_for(300U);
        can_get_stats(&stats);
    }
    can_selftest_result.bus = stats;
    can_selftest_result.stack_free_words = (uint32_t)uxTaskGetStackHighWaterMark(NULL);
    can_selftest_result.done = DONE_MAGIC;
}
