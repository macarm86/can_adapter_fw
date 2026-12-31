/**
 * @file    battery.c
 * @brief   Simulated smart battery: the values and their DroneCAN messages.
 */
#include "battery.h"

#include <string.h>

#include "node.h"
#include "semphr.h"

#include <ardupilot.equipment.power.BatteryCells.h>
#include <ardupilot.equipment.power.BatteryContinuous.h>
#include <ardupilot.equipment.power.BatteryPeriodic.h>
#include <uavcan.equipment.power.BatteryInfo.h>

#define BATTERY_MODEL           "Simulated 6S"
#define BATTERY_NAME            "macarm86_sim6s"    /* manufacturer_product */
#define BATTERY_SERIAL          "SIM-0001"
#define BATTERY_DATE            "31122026"          /* DDMMYYYY */
#define BATTERY_NOMINAL_CELL_V  3.7f
#define BATTERY_MIN_CELL_V      3.3f
#define BATTERY_MAX_CELL_V      4.2f
#define BATTERY_CHARGE_A        10.0f
#define BATTERY_DISCHARGE_A     100.0f
#define BATTERY_BURST_A         150.0f

#define KELVIN_OFFSET           273.15f

/* Copy a string literal into a DSDL array: { len, data[] } */
#define SET_STRING(field, text)                                                     \
    do {                                                                            \
        _Static_assert(sizeof(text) - 1U <= sizeof((field).data), "string too long"); \
        (field).len = (uint8_t)(sizeof(text) - 1U);                                 \
        memcpy((field).data, (text), sizeof(text) - 1U);                            \
    } while (0)

static SemaphoreHandle_t mutex;
static battery_t state;

/* Used by battery_publish() only; too big for the stack. */
static union {
    uint8_t info[UAVCAN_EQUIPMENT_POWER_BATTERYINFO_MAX_SIZE];
    uint8_t continuous[ARDUPILOT_EQUIPMENT_POWER_BATTERYCONTINUOUS_MAX_SIZE];
    uint8_t cells[ARDUPILOT_EQUIPMENT_POWER_BATTERYCELLS_MAX_SIZE];
    uint8_t periodic[ARDUPILOT_EQUIPMENT_POWER_BATTERYPERIODIC_MAX_SIZE];
} buffer;

bool battery_init(void)
{
    mutex = xSemaphoreCreateMutex();

    state = (battery_t){
        .id              = 86U,
        .cell_voltage    = { 3.81f, 3.80f, 3.80f, 3.79f, 3.80f, 3.80f },
        .current         = 5.0f,
        .temperature     = 25.0f,
        .soc             = 75.0f,
        .soh             = 96U,
        .design_capacity = 10.0f,
        .full_capacity   = 9.6f,
        .cycles          = 42U,
        .period_ms       = {
            [BATTERY_MSG_INFO]       = 1000U,
            [BATTERY_MSG_CONTINUOUS] = 1000U,
            [BATTERY_MSG_CELLS]      = 1000U,
            [BATTERY_MSG_PERIODIC]   = 5000U,
        },
    };
    return mutex != NULL;
}

void battery_get(battery_t *out)
{
    (void)xSemaphoreTake(mutex, portMAX_DELAY);
    *out = state;
    (void)xSemaphoreGive(mutex);
}

void battery_set(const battery_t *in)
{
    (void)xSemaphoreTake(mutex, portMAX_DELAY);
    state = *in;
    (void)xSemaphoreGive(mutex);
}

float battery_voltage(const battery_t *b)
{
    float sum = 0.0f;
    for (uint32_t i = 0U; i < BATTERY_CELLS; i++) {
        sum += b->cell_voltage[i];
    }
    return sum;
}

static void send_info(const battery_t *b)
{
    static uint8_t transfer_id;
    const float voltage = battery_voltage(b);
    const float full_wh = b->full_capacity * BATTERY_NOMINAL_CELL_V * (float)BATTERY_CELLS;

    struct uavcan_equipment_power_BatteryInfo msg = {
        .temperature             = b->temperature + KELVIN_OFFSET,
        .voltage                 = voltage,
        .current                 = b->current,
        .average_power_10sec     = voltage * b->current,
        .remaining_capacity_wh   = full_wh * b->soc / 100.0f,
        .full_charge_capacity_wh = full_wh,
        .status_flags            = UAVCAN_EQUIPMENT_POWER_BATTERYINFO_STATUS_FLAG_IN_USE,
        .state_of_health_pct     = b->soh,
        .state_of_charge_pct     = (uint8_t)(b->soc + 0.5f),
        .battery_id              = b->id,
    };
    SET_STRING(msg.model_name, BATTERY_MODEL);

    const uint32_t len = uavcan_equipment_power_BatteryInfo_encode(&msg, buffer.info);
    (void)node_broadcast(UAVCAN_EQUIPMENT_POWER_BATTERYINFO_SIGNATURE,
                         UAVCAN_EQUIPMENT_POWER_BATTERYINFO_ID, &transfer_id, buffer.info, len);
}

static void send_continuous(const battery_t *b)
{
    static uint8_t transfer_id;
    struct ardupilot_equipment_power_BatteryContinuous msg = {
        .temperature_cells = b->temperature,
        .temperature_pcb   = b->temperature,
        .temperature_other = b->temperature,
        .current           = b->current,
        .voltage           = battery_voltage(b),
        .state_of_charge   = b->soc,
        .slot_id           = 0U,    /* not provided */
        .capacity_consumed = b->full_capacity * (100.0f - b->soc) / 100.0f,
        .status_flags      =
            ARDUPILOT_EQUIPMENT_POWER_BATTERYCONTINUOUS_STATUS_FLAG_READY_TO_USE |
            ARDUPILOT_EQUIPMENT_POWER_BATTERYCONTINUOUS_STATUS_FLAG_CAPACITY_RELATIVE_TO_FULL,
    };

    const uint32_t len = ardupilot_equipment_power_BatteryContinuous_encode(&msg, buffer.continuous);
    (void)node_broadcast(ARDUPILOT_EQUIPMENT_POWER_BATTERYCONTINUOUS_SIGNATURE,
                         ARDUPILOT_EQUIPMENT_POWER_BATTERYCONTINUOUS_ID, &transfer_id,
                         buffer.continuous, len);
}

static void send_cells(const battery_t *b)
{
    static uint8_t transfer_id;
    struct ardupilot_equipment_power_BatteryCells msg = { .index = 0U };
    msg.voltages.len = BATTERY_CELLS;
    memcpy(msg.voltages.data, b->cell_voltage, sizeof(b->cell_voltage));

    const uint32_t len = ardupilot_equipment_power_BatteryCells_encode(&msg, buffer.cells);
    (void)node_broadcast(ARDUPILOT_EQUIPMENT_POWER_BATTERYCELLS_SIGNATURE,
                         ARDUPILOT_EQUIPMENT_POWER_BATTERYCELLS_ID, &transfer_id,
                         buffer.cells, len);
}

static void send_periodic(const battery_t *b)
{
    static uint8_t transfer_id;
    struct ardupilot_equipment_power_BatteryPeriodic msg = {
        .design_capacity                 = b->design_capacity,
        .cells_in_series                 = BATTERY_CELLS,
        .nominal_voltage                 = BATTERY_NOMINAL_CELL_V * (float)BATTERY_CELLS,
        .discharge_minimum_voltage       = BATTERY_MIN_CELL_V,
        .charging_minimum_voltage        = BATTERY_MIN_CELL_V,
        .charging_maximum_voltage        = BATTERY_MAX_CELL_V,
        .charging_maximum_current        = BATTERY_CHARGE_A,
        .discharge_maximum_current       = BATTERY_DISCHARGE_A,
        .discharge_maximum_burst_current = BATTERY_BURST_A,
        .full_charge_capacity            = b->full_capacity,
        .cycle_count                     = b->cycles,
        .state_of_health                 = b->soh,
    };
    SET_STRING(msg.name, BATTERY_NAME);
    SET_STRING(msg.serial_number, BATTERY_SERIAL);
    SET_STRING(msg.manufacture_date, BATTERY_DATE);

    const uint32_t len = ardupilot_equipment_power_BatteryPeriodic_encode(&msg, buffer.periodic);
    (void)node_broadcast(ARDUPILOT_EQUIPMENT_POWER_BATTERYPERIODIC_SIGNATURE,
                         ARDUPILOT_EQUIPMENT_POWER_BATTERYPERIODIC_ID, &transfer_id,
                         buffer.periodic, len);
}

void battery_publish(TickType_t now)
{
    static void (*const send[BATTERY_MSG_COUNT])(const battery_t *) = {
        [BATTERY_MSG_INFO]       = send_info,
        [BATTERY_MSG_CONTINUOUS] = send_continuous,
        [BATTERY_MSG_CELLS]      = send_cells,
        [BATTERY_MSG_PERIODIC]   = send_periodic,
    };
    static TickType_t last[BATTERY_MSG_COUNT];

    battery_t b;
    battery_get(&b);

    for (uint32_t i = 0U; i < (uint32_t)BATTERY_MSG_COUNT; i++) {
        const TickType_t period = pdMS_TO_TICKS(b.period_ms[i]);
        if ((period != 0U) && ((now - last[i]) >= period)) {
            last[i] += period;      /* keeps the average rate exact */
            if ((now - last[i]) >= period) {
                last[i] = now;      /* it was off or fell behind: no burst */
            }
            send[i](&b);
        }
    }
}
