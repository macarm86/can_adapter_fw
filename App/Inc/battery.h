/**
 * @file    battery.h
 * @brief   Simulated smart battery: the values and their DroneCAN messages.
 */
#ifndef BATTERY_H
#define BATTERY_H

#include <stdbool.h>
#include <stdint.h>

#include "FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BATTERY_CELLS  6U

typedef enum {
    BATTERY_MSG_INFO = 0,       /* uavcan.equipment.power.BatteryInfo */
    BATTERY_MSG_CONTINUOUS,     /* ardupilot.equipment.power.BatteryContinuous */
    BATTERY_MSG_CELLS,          /* ardupilot.equipment.power.BatteryCells */
    BATTERY_MSG_PERIODIC,       /* ardupilot.equipment.power.BatteryPeriodic */
    BATTERY_MSG_COUNT,
} battery_msg_t;

typedef struct {
    uint8_t  id;                        /* battery_id, unique on the bus */
    float    cell_voltage[BATTERY_CELLS];   /* V; the pack voltage is their sum */
    float    current;                   /* A, positive when discharging */
    float    temperature;               /* deg C */
    float    soc;                       /* state of charge, 0..100 % */
    uint8_t  soh;                       /* state of health, 0..100 % */
    float    design_capacity;           /* Ah */
    float    full_capacity;             /* Ah, when fully charged */
    uint16_t cycles;
    uint32_t period_ms[BATTERY_MSG_COUNT];  /* 0 turns a message off */
} battery_t;

/** Set the default values. Call before node_start(). */
bool battery_init(void);

/** Read or replace all values at once. Safe from any task. */
void battery_get(battery_t *out);
void battery_set(const battery_t *in);

/** Pack voltage: the sum of the cells. */
float battery_voltage(const battery_t *b);

/** Send the messages that are due. For the node task only. */
void battery_publish(TickType_t now);

#ifdef __cplusplus
}
#endif

#endif /* BATTERY_H */
