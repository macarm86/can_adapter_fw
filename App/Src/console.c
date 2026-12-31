/**
 * @file    console.c
 * @brief   Text console on USART2. Commands are described in docs/uart-console.md.
 *
 * Floats are printed and parsed by hand: newlib uses malloc() for them.
 */
#include "console.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "battery.h"
#include "can.h"
#include "node.h"
#include "task.h"
#include "uart.h"

#define CONSOLE_STACK_WORDS  512U
#define CONSOLE_PRIORITY     ((UBaseType_t)16)  /* below "app" and "node" */
#define LINE_SIZE            64U
#define MAX_ARGS             4
#define MAX_RATE_HZ          50.0f

#define ARRAY_LEN(a)         (sizeof(a) / sizeof((a)[0]))

typedef struct {
    const char *name;
    const char *args;
    const char *help;
    void (*run)(int argc, char **argv);
} command_t;

static const char *const message_names[BATTERY_MSG_COUNT] = {
    [BATTERY_MSG_INFO]       = "info",
    [BATTERY_MSG_CONTINUOUS] = "continuous",
    [BATTERY_MSG_CELLS]      = "cells",
    [BATTERY_MSG_PERIODIC]   = "periodic",
};

/* Output --------------------------------------------------------------------*/

static void print(const char *format, ...) __attribute__((format(printf, 1, 2)));

static void print(const char *format, ...)
{
    char text[128];
    va_list args;
    va_start(args, format);
    int len = vsnprintf(text, sizeof(text), format, args);
    va_end(args);

    if (len > 0) {
        uart_write(text, ((size_t)len < sizeof(text)) ? (size_t)len : (sizeof(text) - 1U));
    }
}

typedef struct {
    char text[32];
} number_t;

/* Format with 1..3 decimals. Values here are far below the int32_t limit. */
static number_t fixed(float value, int decimals)
{
    int32_t scale = 1;
    for (int i = 0; i < decimals; i++) {
        scale *= 10;
    }
    const float magnitude = (value < 0.0f) ? -value : value;
    const int32_t scaled  = (int32_t)((magnitude * (float)scale) + 0.5f);

    number_t n;
    (void)snprintf(n.text, sizeof(n.text), "%s%ld.%0*ld",
                   ((value < 0.0f) && (scaled != 0)) ? "-" : "",
                   (long)(scaled / scale), decimals, (long)(scaled % scale));
    return n;
}

/* Input ---------------------------------------------------------------------*/

static bool parse_number(const char *text, float *out)
{
    const bool negative = (*text == '-');
    if (negative) {
        text++;
    }

    float value = 0.0f;
    float weight = 1.0f;
    int digits = 0;
    bool fraction = false;
    for (; *text != '\0'; text++) {
        if ((*text == '.') && !fraction) {
            fraction = true;
        } else if ((*text >= '0') && (*text <= '9') && (digits < 9)) {
            digits++;
            if (fraction) {
                weight /= 10.0f;
                value += (float)(*text - '0') * weight;
            } else {
                value = (value * 10.0f) + (float)(*text - '0');
            }
        } else {
            return false;
        }
    }
    *out = negative ? -value : value;
    return digits > 0;
}

static bool parse_in_range(const char *text, float min, float max, float *out)
{
    float value;
    if (!parse_number(text, &value)) {
        print("error: \"%s\" is not a number\r\n", text);
        return false;
    }
    if ((value < min) || (value > max)) {
        print("error: must be %s to %s\r\n", fixed(min, 1).text, fixed(max, 1).text);
        return false;
    }
    *out = value;
    return true;
}

/* Commands ------------------------------------------------------------------*/

static void cmd_status(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    static const char *const states[] = {
        [CAN_STATE_IDLE]   = "no traffic",
        [CAN_STATE_ACTIVE] = "ok",
        [CAN_STATE_ERROR]  = "error",
    };
    can_stats_t s;
    can_get_stats(&s);

    print("node %u  uptime %lu s  CAN %s\r\n", node_id(),
          (unsigned long)(xTaskGetTickCount() / configTICK_RATE_HZ), states[can_get_state()]);
    print("rx %lu  dropped %lu  lost %lu\r\n", (unsigned long)s.rx_frames,
          (unsigned long)s.rx_dropped, (unsigned long)s.rx_hw_lost);
    print("tx %lu  dropped %lu  timeouts %lu\r\n", (unsigned long)s.tx_frames,
          (unsigned long)s.tx_dropped, (unsigned long)s.tx_timeouts);
    print("bus-off %lu  tec %u  rec %u  last error %u\r\n", (unsigned long)s.bus_off,
          s.tec, s.rec, s.last_error);
    print("heap free %lu, lowest %lu  console stack free %lu\r\n",
          (unsigned long)xPortGetFreeHeapSize(), (unsigned long)xPortGetMinimumEverFreeHeapSize(),
          (unsigned long)(uxTaskGetStackHighWaterMark(NULL) * sizeof(StackType_t)));
}

static void cmd_nodes(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    static const char *const health[] = { "ok", "warning", "error", "critical" };
    node_peer_t peer;
    uint32_t count = 0U;

    for (uint32_t i = 0U; node_get_peer(i, &peer); i++) {
        const bool online = peer.age_ms < 3000U;    /* OFFLINE_TIMEOUT_MS in DSDL */
        print("%3u  %-8s  uptime %lu s  %s\r\n", peer.id,
              online ? health[peer.health & 3U] : "offline",
              (unsigned long)peer.uptime_sec, peer.name);
        count++;
    }
    if (count == 0U) {
        print("no other nodes\r\n");
    }
}

static void cmd_battery(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    battery_t b;
    battery_get(&b);

    print("id %u  %s V  %s A  %s C\r\n", b.id, fixed(battery_voltage(&b), 2).text,
          fixed(b.current, 2).text, fixed(b.temperature, 1).text);
    print("soc %s %%  soh %u %%  cycles %u\r\n", fixed(b.soc, 1).text, b.soh, b.cycles);
    print("cells");
    for (uint32_t i = 0U; i < BATTERY_CELLS; i++) {
        print("  %s", fixed(b.cell_voltage[i], 3).text);
    }
    print("\r\nrates");
    for (uint32_t i = 0U; i < (uint32_t)BATTERY_MSG_COUNT; i++) {
        if (b.period_ms[i] == 0U) {
            print("  %s off", message_names[i]);
        } else {
            print("  %s %s Hz", message_names[i], fixed(1000.0f / (float)b.period_ms[i], 1).text);
        }
    }
    print("\r\n");
}

static void cmd_set(int argc, char **argv)
{
    battery_t b;
    battery_get(&b);
    float v;

    if ((argc == 4) && (strcmp(argv[1], "cell") == 0)) {
        float cell;
        if (!parse_in_range(argv[2], 1.0f, (float)BATTERY_CELLS, &cell) ||
            !parse_in_range(argv[3], 0.0f, 5.0f, &v)) {
            return;
        }
        b.cell_voltage[(uint32_t)cell - 1U] = v;
    } else if (argc != 3) {
        print("usage: set voltage|current|temp|soc|soh|cycles <value>\r\n"
              "       set cell <1..%u> <volts>\r\n", BATTERY_CELLS);
        return;
    } else if (strcmp(argv[1], "voltage") == 0) {
        if (!parse_in_range(argv[2], 0.0f, 5.0f * (float)BATTERY_CELLS, &v)) {
            return;
        }
        for (uint32_t i = 0U; i < BATTERY_CELLS; i++) {
            b.cell_voltage[i] = v / (float)BATTERY_CELLS;
        }
    } else if (strcmp(argv[1], "current") == 0) {
        if (!parse_in_range(argv[2], -500.0f, 500.0f, &b.current)) {
            return;
        }
    } else if (strcmp(argv[1], "temp") == 0) {
        if (!parse_in_range(argv[2], -50.0f, 150.0f, &b.temperature)) {
            return;
        }
    } else if (strcmp(argv[1], "soc") == 0) {
        if (!parse_in_range(argv[2], 0.0f, 100.0f, &b.soc)) {
            return;
        }
    } else if (strcmp(argv[1], "soh") == 0) {
        if (!parse_in_range(argv[2], 0.0f, 100.0f, &v)) {
            return;
        }
        b.soh = (uint8_t)v;
    } else if (strcmp(argv[1], "cycles") == 0) {
        if (!parse_in_range(argv[2], 0.0f, 65535.0f, &v)) {
            return;
        }
        b.cycles = (uint16_t)v;
    } else {
        print("error: unknown value \"%s\"\r\n", argv[1]);
        return;
    }

    battery_set(&b);
    print("ok\r\n");
}

static void cmd_rate(int argc, char **argv)
{
    if (argc != 3) {
        print("usage: rate info|continuous|cells|periodic|all <Hz>, 0 is off\r\n");
        return;
    }

    float hz;
    if (!parse_in_range(argv[2], 0.0f, MAX_RATE_HZ, &hz)) {
        return;
    }
    const uint32_t period = (hz < 0.001f) ? 0U : (uint32_t)((1000.0f / hz) + 0.5f);

    battery_t b;
    battery_get(&b);
    bool found = false;
    for (uint32_t i = 0U; i < (uint32_t)BATTERY_MSG_COUNT; i++) {
        if ((strcmp(argv[1], "all") == 0) || (strcmp(argv[1], message_names[i]) == 0)) {
            b.period_ms[i] = period;
            found = true;
        }
    }
    if (!found) {
        print("error: unknown message \"%s\"\r\n", argv[1]);
        return;
    }
    battery_set(&b);
    print("ok\r\n");
}

static void print_frame(const can_frame_t *frame)
{
    /* DroneCAN identifier: priority 5, type 16, service flag 1, source 7 bits;
     * a service has type 8, request flag 1 and destination 7 in place of the type */
    char text[80];
    const unsigned source = (unsigned)(frame->id & 0x7FU);
    int len;
    if ((frame->id & 0x80U) != 0U) {
        len = snprintf(text, sizeof(text), "%3u > %-3u %s %-5lu", source,
                       (unsigned)((frame->id >> 8) & 0x7FU),
                       ((frame->id & 0x8000U) != 0U) ? "req" : "res",
                       (unsigned long)((frame->id >> 16) & 0xFFU));
    } else {
        len = snprintf(text, sizeof(text), "%3u > all msg %-5lu", source,
                       (unsigned long)((frame->id >> 8) & 0xFFFFU));
    }
    for (uint32_t i = 0U; i < frame->len; i++) {
        len += snprintf(&text[len], sizeof(text) - (size_t)len, " %02X", frame->data[i]);
    }
    print("%s\r\n", text);
}

static void cmd_monitor(int argc, char **argv)
{
    float source = 0.0f;
    if ((argc == 2) && !parse_in_range(argv[1], 1.0f, 127.0f, &source)) {
        return;
    }

    print("press any key to stop\r\n");
    node_monitor_start((uint8_t)source);
    char c;
    while (!uart_getc(&c, 0U)) {
        can_frame_t frame;
        if (node_monitor_get(&frame, pdMS_TO_TICKS(50U))) {
            print_frame(&frame);
        }
    }
    const uint32_t missed = node_monitor_stop();
    print("stopped, %lu frames not shown\r\n", (unsigned long)missed);
}

static void cmd_help(int argc, char **argv);

static const command_t commands[] = {
    { "help",    "",               "this list",                          cmd_help },
    { "status",  "",               "node, CAN counters, memory",         cmd_status },
    { "nodes",   "",               "other nodes on the bus",             cmd_nodes },
    { "monitor", "[node]",         "show CAN frames, of one node or all", cmd_monitor },
    { "battery", "",               "simulated battery values",           cmd_battery },
    { "set",     "<name> <value>", "change a battery value",             cmd_set },
    { "rate",    "<message> <Hz>", "change a message rate, 0 is off",    cmd_rate },
};

static void cmd_help(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    for (uint32_t i = 0U; i < ARRAY_LEN(commands); i++) {
        print("%-8s %-15s %s\r\n", commands[i].name, commands[i].args, commands[i].help);
    }
}

/* Task ----------------------------------------------------------------------*/

static void run_line(char *line)
{
    char *argv[MAX_ARGS];
    int argc = 0;
    char *save = NULL;
    for (char *word = strtok_r(line, " ", &save); word != NULL; word = strtok_r(NULL, " ", &save)) {
        if (argc == MAX_ARGS) {
            print("error: too many words\r\n");
            return;
        }
        argv[argc] = word;
        argc++;
    }
    if (argc == 0) {
        return;
    }

    for (uint32_t i = 0U; i < ARRAY_LEN(commands); i++) {
        if (strcmp(argv[0], commands[i].name) == 0) {
            commands[i].run(argc, argv);
            return;
        }
    }
    print("error: unknown command \"%s\", try help\r\n", argv[0]);
}

/* Read a line with echo and backspace. Enter may send CR, LF or both. */
static void read_line(char *line, size_t size)
{
    static bool after_cr;
    size_t len = 0U;

    for (;;) {
        char c;
        (void)uart_getc(&c, portMAX_DELAY);

        const bool skip = (c == '\n') && after_cr;
        after_cr = (c == '\r');
        if (skip) {
            continue;
        }

        if ((c == '\r') || (c == '\n')) {
            line[len] = '\0';
            print("\r\n");
            return;
        }
        if ((c == '\b') || (c == 0x7F)) {
            if (len > 0U) {
                len--;
                print("\b \b");
            }
        } else if ((c >= ' ') && (c <= '~') && (len < (size - 1U))) {
            line[len] = c;
            len++;
            uart_write(&c, 1U);
        }
    }
}

static void console_task(void *argument)
{
    (void)argument;
    char line[LINE_SIZE];

    print("\r\nCAN adapter, node %u. Type help.\r\n", node_id());
    for (;;) {
        print("> ");
        read_line(line, sizeof(line));
        run_line(line);
    }
}

bool console_start(void)
{
    return uart_init() && (xTaskCreate(console_task, "console", CONSOLE_STACK_WORDS, NULL,
                                       CONSOLE_PRIORITY, NULL) == pdPASS);
}
