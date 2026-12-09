#include "api/api-commands.h"
#include "firmware.h"
#include "device/device.h"
#include "systime/systime.h"
#include "profiling/profiling.h"
#include "led-task/led-task.h"
#include "button-task/button-task.h"
#include "logic/edge-task/edge-task.h"
#include "pi-task/pi-task.h"
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "uart-task/uart-task.h"
#include "logic/block-task/block-task.h"



static bool parse_u32(const char *text, uint32_t *out)
{
    if (text == NULL || *text == '\0')
    {
        return false;
    }

    for (const char *p = text; *p != '\0'; p++)
    {
        if (*p < '0' || *p > '9')
        {
            return false;
        }
    }

    errno = 0;
    char *end = NULL;
    unsigned long val = strtoul(text, &end, 10);
    if (errno == ERANGE || end == text || *end != '\0' || val > 4294967295UL)
    {
        return false;
    }

    *out = (uint32_t)val;
    return true;
}

#include "logic/edge-task/edge-task.h"
#include "platform/platform.h"

#define BLOCK_SIZE 64

static uint8_t block_tx[BLOCK_SIZE];
static bool block_irq_mode;
#define BASE_UART_BAUD 115200




static void print_edge(platform_line_mode_t mode, bool ok, uint32_t rise_us, uint32_t fall_us)
{
    const char *mode_str = (mode == PLATFORM_LINE_PUSH_PULL) ? "pp" : "od";

    if (!ok)
    {
        printf("edge %s: timeout\r\n", mode_str);
        return;
    }

    printf("edge %s: rise %.1f ms, fall %.1f ms\r\n",
           mode_str,
           (double)rise_us / 1000.0,
           (double)fall_us / 1000.0);
}

static void cmd_edge(const command_t *command)
{
    if (command->argc != 1)
    {
        printf("error: usage edge pp|od\r\n");
        return;
    }

    platform_line_mode_t mode;
    const char *arg = command->argv[0];

    if (strcmp(arg, "pp") == 0)
    {
        mode = PLATFORM_LINE_PUSH_PULL;
    }
    else if (strcmp(arg, "od") == 0)
    {
        mode = PLATFORM_LINE_OPEN_DRAIN;
    }
    else
    {
        printf("error: usage edge pp|od\r\n");
        return;
    }

    if (!edge_task_start(mode, print_edge))
    {
        printf("error: edge is busy\r\n");
    }
}

#define ECHO_MAX_LEN 32

static void print_bytes(const uint8_t *data, size_t size)
{
    for (size_t i = 0; i < size; i++)
    {
        char ch = isprint(data[i]) ? (char)data[i] : '.';
        putchar(ch);
    }
}

static void print_errors(uint32_t errors)
{
    printf("err:");
    if (errors == 0)
    {
        printf(" none");
        return;
    }

    if (errors & PLATFORM_UART_FE)
    {
        printf(" FE");
    }
    if (errors & PLATFORM_UART_PE)
    {
        printf(" PE");
    }
    if (errors & PLATFORM_UART_BE)
    {
        printf(" BE");
    }
    if (errors & PLATFORM_UART_OE)
    {
        printf(" OE");
    }
}

static void print_block(const uint8_t *data, size_t size, uint32_t errors)
{
    platform_uart_rx_irq_set(false);

    bool is_match = (size > 0) && (memcmp(data, block_tx, size) == 0);
    printf("block %s: %u/%u %s, ",
           block_irq_mode ? "irq" : "poll",
           (unsigned int)size,
           (unsigned int)BLOCK_SIZE,
           is_match ? "match" : "mismatch");
    print_errors(errors);
    printf("\r\n");
}

static void cmd_block(const command_t *command)
{
    if (command->argc != 1)
    {
        printf("error: usage block irq|poll\r\n");
        return;
    }

    const char *arg = command->argv[0];
    bool use_irq;
    if (strcmp(arg, "irq") == 0)
    {
        use_irq = true;
    }
    else if (strcmp(arg, "poll") == 0)
    {
        use_irq = false;
    }
    else
    {
        printf("error: usage block irq|poll\r\n");
        return;
    }

    for (size_t i = 0; i < BLOCK_SIZE; i++)
    {
        block_tx[i] = (uint8_t)i;
    }

    block_irq_mode = use_irq;
    platform_uart_rx_irq_set(use_irq);

    if (!uart_task_start(PLATFORM_UART1, PLATFORM_UART0, block_tx, BLOCK_SIZE, print_block))
    {
        platform_uart_rx_irq_set(false);
        printf("error: uart is busy\r\n");
    }
}


static void print_echo(const uint8_t *data, size_t size, uint32_t errors)
{
    printf("rx: ");
    print_bytes(data, size);
    printf(" ");
    print_errors(errors);
    printf("\r\n");
}

#define SCOPE_SAMPLES PLATFORM_BLOCK_MAX
#define SCOPE_BAUD_MIN 9600
#define SCOPE_TEXT_MAX 4

static uint32_t scope_baud;
static uint8_t scope_rx_data[SCOPE_TEXT_MAX];
static size_t scope_rx_size;
static uint32_t scope_rx_errors;

static void print_scope_rx(const uint8_t *data, size_t size, uint32_t errors)
{
    scope_rx_size = (size <= SCOPE_TEXT_MAX) ? size : SCOPE_TEXT_MAX;
    memcpy(scope_rx_data, data, scope_rx_size);
    scope_rx_errors = errors;
}

static void print_scope(const uint16_t *samples, uint32_t count, uint32_t time_us)
{
    (void)time_us;
    platform_uart_baud_set(PLATFORM_UART0, BASE_UART_BAUD);
    platform_uart_baud_set(PLATFORM_UART1, BASE_UART_BAUD);

    printf("scope: %lu samples, %u Hz, %lu baud, uart1 ",
           (unsigned long)count,
           (unsigned int)PLATFORM_SAMPLE_RATE_HZ,
           (unsigned long)scope_baud);
    print_bytes(scope_rx_data, scope_rx_size);
    printf(" ");
    print_errors(scope_rx_errors);
    printf("\r\n");

    for (uint32_t i = 0; i < count; i++)
    {
        if (i % 16 == 0 && i > 0)
        {
            printf("\r\n");
        }
        else if (i % 16 != 0)
        {
            printf(" ");
        }
        printf("%u", (unsigned int)samples[i]);
    }
    if (count > 0)
    {
        printf("\r\n");
    }
    printf("scope: end\r\n");
}


static void cmd_scope(const command_t *command)
{
    uint32_t baud = 0;
    if (command->argc != 2 || !parse_u32(command->argv[0], &baud))
    {
        printf("error: usage scope <baud> <text>\r\n");
        return;
    }

    const char *text = command->argv[1];
    size_t len = strlen(text);
    if (baud < SCOPE_BAUD_MIN || baud > BASE_UART_BAUD || len == 0 || len > SCOPE_TEXT_MAX)
    {
        printf("error: usage scope <baud> <text>\r\n");
        return;
    }

    scope_baud = baud;
    scope_rx_size = 0;
    scope_rx_errors = 0;

    platform_uart_baud_set(PLATFORM_UART0, baud);
    platform_uart_baud_set(PLATFORM_UART1, baud);

    if (!block_task_start(SCOPE_SAMPLES, print_scope))
    {
        platform_uart_baud_set(PLATFORM_UART0, BASE_UART_BAUD);
        platform_uart_baud_set(PLATFORM_UART1, BASE_UART_BAUD);
        printf("error: adc busy\r\n");
        return;
    }

    if (!uart_task_start(PLATFORM_UART0, PLATFORM_UART1, (const uint8_t *)text, len, print_scope_rx))
    {
        printf("error: uart is busy\r\n");
    }
}

static void cmd_loop(const command_t *command)
{
    if (command->argc != 1)
    {
        printf("error: usage loop internal|pins\r\n");
        return;
    }

    const char *arg = command->argv[0];
    if (strcmp(arg, "internal") == 0)
    {
        platform_uart_loop_set(true);
        printf("loop: internal\r\n");
    }
    else if (strcmp(arg, "pins") == 0)
    {
        platform_uart_loop_set(false);
        printf("loop: pins\r\n");
    }
    else
    {
        printf("error: usage loop internal|pins\r\n");
    }
}

static void cmd_echo(const command_t *command)
{
    if (command->argc != 1)
    {
        printf("error: usage echo <text>\r\n");
        return;
    }

    const char *text = command->argv[0];
    size_t len = strlen(text);
    if (len > ECHO_MAX_LEN)
    {
        printf("error: text longer than 32\r\n");
        return;
    }

    if (!uart_task_start(PLATFORM_UART0, PLATFORM_UART0, (const uint8_t *)text, len, print_echo))
    {
        printf("error: uart is busy\r\n");
    }
}



static const char *led_state_name(led_state_t state)
{
    switch (state)
    {
        case LED_STATE_OFF:   return "off";
        case LED_STATE_ON:    return "on";
        case LED_STATE_BLINK: return "blink";
        default:              return "unknown";
    }
}

static void print_led_status(void)
{
    printf("led: %s, period %lu ms\r\n",
           led_state_name(led_task_get_state()),
           (unsigned long)led_task_get_period_ms());
}

static void cmd_info(const command_t *command)
{
    (void)command;
    device_info_t info;
    device_get_info(&info);

    printf("name: %s\r\n", FIRMWARE_NAME);
    printf("version: %s\r\n", FIRMWARE_VERSION);
    printf("project: %s\r\n", FIRMWARE_PROJECT);
    printf("repo: %s\r\n", FIRMWARE_REPO);
    printf("board: %s\r\n", info.board);
    printf("serial: %s\r\n", info.serial);
    printf("chip: manufacturer 0x%03x, part 0x%04x, revision %u\r\n",
           (unsigned int)info.chip_manufacturer,
           (unsigned int)info.chip_part,
           (unsigned int)info.chip_revision);
    printf("pico-sdk: %s\r\n", info.sdk_version);
}

static void cmd_uptime(const command_t *command)
{
    (void)command;
    printf("uptime: %llu ms\r\n", (unsigned long long)systime_ms());
}

static void cmd_led_enable(const command_t *command)
{
    (void)command;
    led_task_set_state(LED_STATE_ON);
    print_led_status();
}

static void cmd_led_disable(const command_t *command)
{
    (void)command;
    led_task_set_state(LED_STATE_OFF);
    print_led_status();
}

static void cmd_led_blink(const command_t *command)
{
    (void)command;
    led_task_set_state(LED_STATE_BLINK);
    print_led_status();
}

static void cmd_led_period(const command_t *command)
{
    uint32_t period_ms = 0;
    if (command->argc != 1 || !parse_u32(*command->argv, &period_ms))
    {
        printf("error: usage led_period <period_ms>\r\n");
        return;
    }

    if (period_ms == 0)
    {
        printf("error: period_ms must be greater than 0\r\n");
        return;
    }

    led_task_set_period_ms(period_ms);
    print_led_status();
}

static void cmd_button(const command_t *command)
{
    (void)command;
    printf("button: %s, presses %lu\r\n",
           button_task_is_pressed() ? "pressed" : "released",
           (unsigned long)button_task_get_press_count());
}

static void cmd_pi_start(const command_t *command)
{
    uint32_t terms = 1000000U;

    if (command->argc > 1)
    {
        printf("error: usage pi_start [<terms>]\r\n");
        return;
    }

    if (command->argc == 1)
    {
        if (!parse_u32(*command->argv, &terms))
        {
            printf("error: usage pi_start [<terms>]\r\n");
            return;
        }
        if (terms == 0)
        {
            printf("error: terms must be greater than 0\r\n");
            return;
        }
    }

    if (!pi_task_start(terms))
    {
        printf("error: pi is busy\r\n");
        return;
    }

    printf("pi: started, %lu terms\r\n", (unsigned long)terms);
}

static void cmd_pi(const command_t *command)
{
    (void)command;
    pi_state_t state = pi_task_get_state();

    if (state == PI_STATE_NOT_STARTED)
    {
        printf("pi: not started\r\n");
    }
    else if (state == PI_STATE_RUNNING)
    {
        printf("pi: running\r\n");
    }
    else
    {
        uint32_t elapsed_ms = 0;
        double pi = pi_task_get_result(&elapsed_ms);
        printf("pi: %.9f in %lu ms\r\n", pi, (unsigned long)elapsed_ms);
    }
}

#define BASE_UART_BAUD 115200

static const char text_line[] = "0123456789ABCDEFGHIJKLMNOPQRSTUV";

static bool parse_i32(const char *text, int32_t *out)
{
    if (text == NULL || *text == '\0')
    {
        return false;
    }

    const char *p = text;
    if (*p == '-' || *p == '+')
    {
        p++;
    }
    if (*p == '\0')
    {
        return false;
    }

    for (; *p != '\0'; p++)
    {
        if (*p < '0' || *p > '9')
        {
            return false;
        }
    }

    errno = 0;
    char *end = NULL;
    long val = strtol(text, &end, 10);
    if (errno == ERANGE || end == text || *end != '\0' || val < -2147483648L || val > 2147483647L)
    {
        return false;
    }

    *out = (int32_t)val;
    return true;
}

static bool parse_parity(const char *text, platform_parity_t *out)
{
    if (strcmp(text, "none") == 0)
    {
        *out = PLATFORM_PARITY_NONE;
        return true;
    }
    if (strcmp(text, "even") == 0)
    {
        *out = PLATFORM_PARITY_EVEN;
        return true;
    }
    if (strcmp(text, "odd") == 0)
    {
        *out = PLATFORM_PARITY_ODD;
        return true;
    }
    return false;
}

static void print_link_back(const uint8_t *data, size_t size, uint32_t errors)
{
    printf("1->0: ");
    print_bytes(data, size);
    printf(" ");
    print_errors(errors);
    printf("\r\n");
}

static void print_link_forth(const uint8_t *data, size_t size, uint32_t errors)
{
    printf("0->1: ");
    print_bytes(data, size);
    printf(" ");
    print_errors(errors);
    printf("\r\n");

    if (!uart_task_start(PLATFORM_UART1, PLATFORM_UART0, data, size, print_link_back))
    {
        printf("error: uart is busy\r\n");
    }
}

static void cmd_link(const command_t *command)
{
    if (command->argc != 1)
    {
        printf("error: usage link <text>\r\n");
        return;
    }

    const char *text = command->argv[0];
    size_t len = strlen(text);
    if (len > ECHO_MAX_LEN)
    {
        printf("error: text longer than 32\r\n");
        return;
    }

    if (!uart_task_start(PLATFORM_UART0, PLATFORM_UART1, (const uint8_t *)text, len, print_link_forth))
    {
        printf("error: uart is busy\r\n");
    }
}

static void cmd_baud_shift(const command_t *command)
{
    int32_t percent = 0;
    if (command->argc != 1 || !parse_i32(command->argv[0], &percent))
    {
        printf("error: usage baud_shift <percent>\r\n");
        return;
    }

    if (percent < -50 || percent > 50)
    {
        printf("error: percent must be -50..50\r\n");
        return;
    }

    uint32_t target_baud = (uint32_t)((int64_t)BASE_UART_BAUD * (100 + percent) / 100);
    uint32_t actual_baud = platform_uart_baud_set(PLATFORM_UART1, target_baud);
    printf("baud_shift: uart1 %lu baud\r\n", (unsigned long)actual_baud);
}

static void print_text(const uint8_t *data, size_t size, uint32_t errors)
{
    printf("text: %u chars ", (unsigned int)size);
    print_bytes(data, size);
    printf(" ");
    print_errors(errors);
    printf("\r\n");
}

static void cmd_text(const command_t *command)
{
    if (command->argc != 0)
    {
        printf("error: usage text\r\n");
        return;
    }

    if (!uart_task_start(PLATFORM_UART1, PLATFORM_UART0, (const uint8_t *)text_line, sizeof(text_line) - 1, print_text))
    {
        printf("error: uart is busy\r\n");
    }
}

static void cmd_parity(const command_t *command)
{
    platform_parity_t rx_parity;
    platform_parity_t tx_parity;

    if (command->argc != 2 ||
        !parse_parity(command->argv[0], &rx_parity) ||
        !parse_parity(command->argv[1], &tx_parity))
    {
        printf("error: usage parity none|even|odd none|even|odd\r\n");
        return;
    }

    platform_uart_parity_set(PLATFORM_UART0, rx_parity);
    platform_uart_parity_set(PLATFORM_UART1, tx_parity);
    printf("parity: uart0 %s, uart1 %s\r\n", command->argv[0], command->argv[1]);
}


static void cmd_profiling(const command_t *command)
{
    (void)command;
#if PROFILING_ENABLED
    profiling_result_t res;
    for (uint32_t id = 0; id < PROFILING_MAX_STOPWATCHES; id++)
    {
        if (profiling_get(id, &res))
        {
            printf("%-10s count %-10lu mean %.2f us  max %lu us\r\n",
                   res.name,
                   (unsigned long)res.count,
                   res.mean_us,
                   (unsigned long)res.max_us);
        }
    }
#else
    printf("profiling is disabled in this build\r\n");
#endif
}


static void cmd_profiling_reset(const command_t *command)
{
    (void)command;
    profiling_reset();
    printf("profiling reset\r\n");
}

const api_command_t api_commands[] = {
    { "edge", "rise and fall of the RC line: edge pp|od", cmd_edge },
    { "info",            "device passport",                cmd_info },
    { "uptime",          "time since reset",               cmd_uptime },
    { "led_enable",      "turn led on",                    cmd_led_enable },
    { "led_disable",     "turn led off",                   cmd_led_disable },
    { "led_blink",       "blink led",                      cmd_led_blink },
    { "led_period",      "set led blink period",           cmd_led_period },
    { "button",          "button state and press count",   cmd_button },
    { "pi_start",        "start pi calculation",           cmd_pi_start },
    { "pi",              "pi calculation result or state", cmd_pi },
    { "profiling",       "stopwatch measurements",         cmd_profiling },
    { "profiling_reset", "reset stopwatch measurements",   cmd_profiling_reset },
    { "loop", "UART0 loopback: loop internal|pins", cmd_loop },
    { "echo", "text through UART0 and back: echo <text>", cmd_echo },
    { "link", "text from UART0 to UART1 and back: link <text>", cmd_link },
    { "baud_shift", "shift UART1 baud rate: baud_shift <percent>", cmd_baud_shift },
    { "text", "32 characters from UART1 to UART0", cmd_text },
    { "parity", "parity of UART0 and UART1: parity <rx> <tx>", cmd_parity },
    { "block", "64 bytes from UART1 to UART0: block irq|poll", cmd_block },
    { "scope", "UART0 line on ADC: scope <baud> <text>", cmd_scope },

};

const uint32_t api_command_count = sizeof(api_commands) / sizeof(api_commands[0]);

