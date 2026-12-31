/**
 * @file    node.h
 * @brief   DroneCAN node: NodeStatus and GetNodeInfo on top of the CAN driver.
 */
#ifndef NODE_H
#define NODE_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Create the DroneCAN task. Call after can_init(). */
bool node_start(void);

#ifdef __cplusplus
}
#endif

#endif /* NODE_H */
