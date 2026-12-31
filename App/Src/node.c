/**
 * @file    node.c
 * @brief   DroneCAN node: status, node info, list of other nodes, sending messages.
 *
 * libcanard is not thread-safe: only the node task may use the instance.
 */
#include "node.h"

#include <string.h>

#include "battery.h"
#include "can.h"
#include "main.h"
#include "queue.h"
#include "task.h"

#include <canard.h>
#include <uavcan.protocol.GetNodeInfo.h>
#include <uavcan.protocol.NodeStatus.h>

#define NODE_ID                 86U
#define NODE_NAME               "com.github.macarm86.can_adapter"
#define NODE_SW_MAJOR           0U
#define NODE_SW_MINOR           1U
#define NODE_HW_MAJOR           1U
#define NODE_HW_MINOR           0U

#define NODE_TASK_STACK_WORDS   512U
#define NODE_TASK_PRIORITY      ((UBaseType_t)25)   /* above "app" (24) */
#define NODE_POOL_SIZE          2048U
#define NODE_POLL               pdMS_TO_TICKS(10U)
#define NODE_STATUS_PERIOD      pdMS_TO_TICKS(1000U)

#define NODE_MAX_PEERS          16U
#define NODE_INFO_TRIES         5U
#define NODE_MONITOR_QUEUE_LEN  32U
#define NODE_MONITOR_OFF        0xFFU

#define UID_SIZE                12U     /* the STM32 unique ID is 96 bits */

/* Set by CMake from git; 0 when unknown */
#ifndef FW_VCS_COMMIT
#define FW_VCS_COMMIT           0U
#endif

static CanardInstance canard;
static uint8_t canard_pool[NODE_POOL_SIZE] __attribute__((aligned(8)));

typedef struct {
    node_peer_t info;
    TickType_t  last_seen;
    uint8_t     tries;      /* GetNodeInfo requests sent */
} peer_t;

/* Written by the node task, read by others in a critical section. */
static peer_t   peers[NODE_MAX_PEERS];
static uint32_t peer_count;

static QueueHandle_t     monitor_queue;
static volatile uint8_t  monitor_source = NODE_MONITOR_OFF;
static volatile uint32_t monitor_missed;

static uint64_t time_usec(void)
{
    return (uint64_t)xTaskGetTickCount() * 1000U * portTICK_PERIOD_MS;
}

bool node_broadcast(uint64_t signature, uint16_t type_id, uint8_t *transfer_id,
                    const uint8_t *payload, uint32_t len)
{
    CanardTxTransfer transfer;
    canardInitTxTransfer(&transfer);
    transfer.transfer_type       = CanardTransferTypeBroadcast;
    transfer.data_type_signature = signature;
    transfer.data_type_id        = type_id;
    transfer.inout_transfer_id   = transfer_id;
    transfer.priority            = CANARD_TRANSFER_PRIORITY_LOW;
    transfer.payload             = payload;
    transfer.payload_len         = (uint16_t)len;
    return canardBroadcastObj(&canard, &transfer) >= 0;
}

static struct uavcan_protocol_NodeStatus make_status(void)
{
    return (struct uavcan_protocol_NodeStatus){
        .uptime_sec = (uint32_t)(time_usec() / 1000000U),
        .health     = UAVCAN_PROTOCOL_NODESTATUS_HEALTH_OK,
        .mode       = UAVCAN_PROTOCOL_NODESTATUS_MODE_OPERATIONAL,
    };
}

static void send_status(void)
{
    static uint8_t transfer_id;
    uint8_t buffer[UAVCAN_PROTOCOL_NODESTATUS_MAX_SIZE];
    struct uavcan_protocol_NodeStatus status = make_status();

    const uint32_t len = uavcan_protocol_NodeStatus_encode(&status, buffer);
    (void)node_broadcast(UAVCAN_PROTOCOL_NODESTATUS_SIGNATURE, UAVCAN_PROTOCOL_NODESTATUS_ID,
                         &transfer_id, buffer, len);
}

static void send_node_info(CanardRxTransfer *request)
{
    /* Too big for the stack; only the node task gets here. */
    static struct uavcan_protocol_GetNodeInfoResponse info;
    static uint8_t buffer[UAVCAN_PROTOCOL_GETNODEINFO_RESPONSE_MAX_SIZE];

    memset(&info, 0, sizeof(info));
    info.status = make_status();
    info.software_version.major = NODE_SW_MAJOR;
    info.software_version.minor = NODE_SW_MINOR;
    if (FW_VCS_COMMIT != 0U) {
        info.software_version.optional_field_flags =
            UAVCAN_PROTOCOL_SOFTWAREVERSION_OPTIONAL_FIELD_FLAG_VCS_COMMIT;
        info.software_version.vcs_commit = FW_VCS_COMMIT;
    }
    info.hardware_version.major = NODE_HW_MAJOR;
    info.hardware_version.minor = NODE_HW_MINOR;
    memcpy(info.hardware_version.unique_id, (const void *)UID_BASE, UID_SIZE);
    info.name.len = (uint8_t)(sizeof(NODE_NAME) - 1U);
    memcpy(info.name.data, NODE_NAME, info.name.len);

    const uint8_t client = request->source_node_id;
    uint8_t transfer_id  = request->transfer_id;    /* a response repeats the request's */

    CanardTxTransfer transfer;
    canardInitTxTransfer(&transfer);
    transfer.transfer_type       = CanardTransferTypeResponse;
    transfer.data_type_signature = UAVCAN_PROTOCOL_GETNODEINFO_RESPONSE_SIGNATURE;
    transfer.data_type_id        = UAVCAN_PROTOCOL_GETNODEINFO_RESPONSE_ID;
    transfer.inout_transfer_id   = &transfer_id;
    transfer.priority            = request->priority;
    transfer.payload_len         = (uint16_t)uavcan_protocol_GetNodeInfoResponse_encode(&info, buffer);
    transfer.payload             = buffer;

    canardReleaseRxTransferPayload(&canard, request);
    (void)canardRequestOrRespondObj(&canard, client, &transfer);
}

static peer_t *find_peer(uint8_t id)
{
    for (uint32_t i = 0U; i < peer_count; i++) {
        if (peers[i].info.id == id) {
            return &peers[i];
        }
    }
    return NULL;
}

static void on_node_status(const CanardRxTransfer *transfer)
{
    struct uavcan_protocol_NodeStatus status;
    if ((transfer->source_node_id == 0U) || uavcan_protocol_NodeStatus_decode(transfer, &status)) {
        return;
    }

    taskENTER_CRITICAL();
    peer_t *peer = find_peer(transfer->source_node_id);
    if ((peer == NULL) && (peer_count < NODE_MAX_PEERS)) {
        peer = &peers[peer_count];
        peer->info.id = transfer->source_node_id;
        peer_count++;
    }
    if (peer != NULL) {
        if (status.uptime_sec < peer->info.uptime_sec) {
            /* It restarted and may be running something else: ask again */
            peer->info.name[0] = '\0';
            peer->tries = 0U;
        }
        peer->info.health     = status.health;
        peer->info.uptime_sec = status.uptime_sec;
        peer->last_seen       = xTaskGetTickCount();
    }
    taskEXIT_CRITICAL();
}

static void on_node_info(const CanardRxTransfer *transfer)
{
    /* Too big for the stack; only the node task gets here. */
    static struct uavcan_protocol_GetNodeInfoResponse info;
    if (uavcan_protocol_GetNodeInfoResponse_decode(transfer, &info)) {
        return;
    }

    taskENTER_CRITICAL();
    peer_t *peer = find_peer(transfer->source_node_id);
    if (peer != NULL) {
        size_t len = info.name.len;
        if (len >= sizeof(peer->info.name)) {
            len = sizeof(peer->info.name) - 1U;
        }
        memcpy(peer->info.name, info.name.data, len);
        peer->info.name[len] = '\0';
    }
    taskEXIT_CRITICAL();
}

/* Ask one node without a name for its GetNodeInfo. Called once a second. */
static void request_node_info(void)
{
    static uint8_t transfer_id;

    for (uint32_t i = 0U; i < peer_count; i++) {
        peer_t *peer = &peers[i];
        if ((peer->info.name[0] != '\0') || (peer->tries >= NODE_INFO_TRIES)) {
            continue;
        }
        peer->tries++;

        CanardTxTransfer transfer;
        canardInitTxTransfer(&transfer);
        transfer.transfer_type       = CanardTransferTypeRequest;
        transfer.data_type_signature = UAVCAN_PROTOCOL_GETNODEINFO_REQUEST_SIGNATURE;
        transfer.data_type_id        = UAVCAN_PROTOCOL_GETNODEINFO_REQUEST_ID;
        transfer.inout_transfer_id   = &transfer_id;
        transfer.priority            = CANARD_TRANSFER_PRIORITY_LOW;
        (void)canardRequestOrRespondObj(&canard, peer->info.id, &transfer);
        return;
    }
}

static bool should_accept(const CanardInstance *ins, uint64_t *out_signature, uint16_t data_type_id,
                          CanardTransferType transfer_type, uint8_t source_node_id)
{
    (void)ins;
    (void)source_node_id;

    if ((transfer_type == CanardTransferTypeRequest) &&
        (data_type_id == UAVCAN_PROTOCOL_GETNODEINFO_REQUEST_ID)) {
        *out_signature = UAVCAN_PROTOCOL_GETNODEINFO_REQUEST_SIGNATURE;
        return true;
    }
    if ((transfer_type == CanardTransferTypeResponse) &&
        (data_type_id == UAVCAN_PROTOCOL_GETNODEINFO_RESPONSE_ID)) {
        *out_signature = UAVCAN_PROTOCOL_GETNODEINFO_RESPONSE_SIGNATURE;
        return true;
    }
    if ((transfer_type == CanardTransferTypeBroadcast) &&
        (data_type_id == UAVCAN_PROTOCOL_NODESTATUS_ID)) {
        *out_signature = UAVCAN_PROTOCOL_NODESTATUS_SIGNATURE;
        return true;
    }
    return false;
}

static void on_transfer(CanardInstance *ins, CanardRxTransfer *transfer)
{
    (void)ins;

    if ((transfer->transfer_type == CanardTransferTypeRequest) &&
        (transfer->data_type_id == UAVCAN_PROTOCOL_GETNODEINFO_REQUEST_ID)) {
        send_node_info(transfer);
    } else if ((transfer->transfer_type == CanardTransferTypeResponse) &&
               (transfer->data_type_id == UAVCAN_PROTOCOL_GETNODEINFO_RESPONSE_ID)) {
        on_node_info(transfer);
    } else if ((transfer->transfer_type == CanardTransferTypeBroadcast) &&
               (transfer->data_type_id == UAVCAN_PROTOCOL_NODESTATUS_ID)) {
        on_node_status(transfer);
    }
}

static void monitor(const can_frame_t *frame)
{
    const uint8_t source = monitor_source;
    if ((source == NODE_MONITOR_OFF) || ((source != 0U) && (source != (frame->id & 0x7FU)))) {
        return;
    }
    if (xQueueSend(monitor_queue, frame, 0U) != pdTRUE) {
        monitor_missed++;
    }
}

static void handle_frame(const can_frame_t *frame)
{
    monitor(frame);

    CanardCANFrame rx = {
        .id       = frame->id | CANARD_CAN_FRAME_EFF,
        .data_len = frame->len,
    };
    memcpy(rx.data, frame->data, frame->len);
    /* Errors are normal here: most frames on the bus are not for this node. */
    (void)canardHandleRxFrame(&canard, &rx, time_usec());
}

static void flush_tx(void)
{
    const CanardCANFrame *tx;
    while ((tx = canardPeekTxQueue(&canard)) != NULL) {
        can_frame_t frame = {
            .id  = tx->id & CANARD_CAN_EXT_ID_MASK,
            .len = tx->data_len,
        };
        memcpy(frame.data, tx->data, tx->data_len);
        if (!can_send(&frame, NODE_POLL)) {
            break;      /* the driver queue is full: keep the frame and retry */
        }
        canardPopTxQueue(&canard);
        monitor(&frame);
    }
}

static void node_task(void *argument)
{
    (void)argument;

    canardInit(&canard, canard_pool, sizeof(canard_pool), on_transfer, should_accept, NULL);
    canardSetLocalNodeID(&canard, NODE_ID);

    TickType_t last_status = xTaskGetTickCount();

    for (;;) {
        can_frame_t frame;
        if (can_receive(&frame, NODE_POLL)) {
            handle_frame(&frame);
        }

        if ((xTaskGetTickCount() - last_status) >= NODE_STATUS_PERIOD) {
            last_status += NODE_STATUS_PERIOD;
            send_status();
            request_node_info();
            canardCleanupStaleTransfers(&canard, time_usec());
        }
        battery_publish(xTaskGetTickCount());
        flush_tx();
    }
}

uint8_t node_id(void)
{
    return NODE_ID;
}

bool node_get_peer(uint32_t index, node_peer_t *out)
{
    bool found = false;
    taskENTER_CRITICAL();
    if (index < peer_count) {
        *out = peers[index].info;
        out->age_ms = (uint32_t)(xTaskGetTickCount() - peers[index].last_seen) * portTICK_PERIOD_MS;
        found = true;
    }
    taskEXIT_CRITICAL();
    return found;
}

void node_monitor_start(uint8_t source)
{
    (void)xQueueReset(monitor_queue);
    monitor_missed = 0U;
    monitor_source = source;
}

bool node_monitor_get(can_frame_t *frame, TickType_t timeout)
{
    return xQueueReceive(monitor_queue, frame, timeout) == pdTRUE;
}

uint32_t node_monitor_stop(void)
{
    monitor_source = NODE_MONITOR_OFF;
    return monitor_missed;
}

bool node_start(void)
{
    monitor_queue = xQueueCreate(NODE_MONITOR_QUEUE_LEN, sizeof(can_frame_t));
    if (monitor_queue == NULL) {
        return false;
    }
    return xTaskCreate(node_task, "node", NODE_TASK_STACK_WORDS, NULL,
                       NODE_TASK_PRIORITY, NULL) == pdPASS;
}
