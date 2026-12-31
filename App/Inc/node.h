/**
 * @file    node.h
 * @brief   DroneCAN node: status, node info and sending messages.
 */
#ifndef NODE_H
#define NODE_H

#include <stdbool.h>
#include <stdint.h>

#include "can.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Another node on the bus */
typedef struct {
    uint8_t  id;
    uint8_t  health;        /* UAVCAN_PROTOCOL_NODESTATUS_HEALTH_x */
    uint32_t uptime_sec;
    uint32_t age_ms;        /* since its last NodeStatus */
    char     name[40];      /* empty until it answers GetNodeInfo */
} node_peer_t;

/** Create the DroneCAN task. Call after can_init(). */
bool node_start(void);

uint8_t node_id(void);

/** Get a node by its place in the list. Returns false past the end. */
bool node_get_peer(uint32_t index, node_peer_t *out);

/**
 * Copy sent and received CAN frames to a queue, for one reader task.
 * @p source selects one node, 0 selects all.
 */
void node_monitor_start(uint8_t source);
bool node_monitor_get(can_frame_t *frame, TickType_t timeout);
/** Returns the number of frames that did not fit into the queue. */
uint32_t node_monitor_stop(void);

/**
 * Queue a broadcast message. For the node task only: libcanard is not
 * thread-safe. @p transfer_id must be a static variable, one per message type.
 * Returns false if the libcanard pool is full.
 */
bool node_broadcast(uint64_t signature, uint16_t type_id, uint8_t *transfer_id,
                    const uint8_t *payload, uint32_t len);

#ifdef __cplusplus
}
#endif

#endif /* NODE_H */
