/**
 * @file    node.h
 * @brief   DroneCAN node: status, node info and sending messages.
 */
#ifndef NODE_H
#define NODE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Create the DroneCAN task. Call after can_init(). */
bool node_start(void);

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
