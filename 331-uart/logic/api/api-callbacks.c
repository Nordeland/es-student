#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>

#include <device/device.h>
#include <profiling/profiling.h>
#include <systime/systime.h>
#include <led-task/led-task.h>
#include <button-task/button-task.h>
#include <pi-task/pi-task.h>
#include <edge-task/edge-task.h>
#include <uart-task/uart-task.h>
#include <block-task/block-task.h>

#include "api-commands.h"
#include "firmware.h"
#include "platform/platform.h"

#define ECHO_MAX 32
#define BLOCK_SIZE 64
#define SCOPE_SAMPLES PLATFORM_BLOCK_MAX
#define SCOPE_BAUD_MIN 9600
#define SCOPE_TEXT_MAX 4

static const char text_line[] = "0123456789ABCDEFGHIJKLMNOPQRSTUV";

static uint8_t block_data[BLOCK_SIZE];
static const char *block_mode = "irq";

static uint32_t scope_baud = 115200;
static uint8_t scope_rx_data[UART_TASK_MAX];
static size_t scope_rx_size = 0;
static uint32_t scope_rx_errors = 0;

static bool parse_u32(const char *text, uint32_t *value)
{
    if (!isdigit((unsigned char)text[0])) return false;

    char *end;
    errno = 0;
    unsigned long number = strtoul(text, &end, 10);

    if (*end != '\0' || errno == ERANGE || number > UINT32_MAX)
    {
        return false;
    }

    *value = (uint32_t)number;
    return true;
}

static bool parse_i32(const char *text, int32_t *value)
{
    char *end;
    errno = 0;
    long number = strtol(text, &end, 10);

    if (end == text || *end != '\0' || errno == ERANGE ||
        number < INT32_MIN || number > INT32_MAX)
    {
        return false;
    }

    *value = (int32_t)number;
    return true;
}

static void print_led_state(void)
{
    led_state_t state = led_task_get_state();
    const char *state_str = "off";

    if (state == LED_STATE_ON) state_str = "on";
    else if (state == LED_STATE_BLINK) state_str = "blink";

    printf("led: %s, period %u ms\n",
           state_str,
           (unsigned)led_task_get_period_ms());
}

static void cmd_info(const command_t *command)
{
    (void)command;

    device_info_t info;
    device_get_info(&info);

    printf("name: %s\n", FIRMWARE_NAME);
    printf("version: %s\n", FIRMWARE_VERSION);
    printf("project: %s\n", FIRMWARE_PROJECT);
    printf("repo: %s\n", FIRMWARE_REPO);
    printf("board: %s\n", info.board);
    printf("serial: %s\n", info.serial);
    printf("chip: manufacturer 0x%03x, part 0x%04x, revision %u\n",
           (unsigned)info.manufacturer,
           (unsigned)info.part,
           (unsigned)info.revision);
    printf("pico-sdk: %s\n", info.sdk_version);
}

static void cmd_uptime(const command_t *command)
{
    (void)command;
    printf("uptime: %llu ms\n",
           (unsigned long long)systime_ms());
}

static void cmd_profiling(const command_t *command)
{
    (void)command;

#if PROFILING_ENABLED
    profiling_result_t res;

    for (uint32_t i = 0; i < STOPWATCH_COUNT; i++)
    {
        if (profiling_get(i, &res))
        {
            printf("%-10s count %-8u mean %.2f us  max %u us\n",
                   res.name,
                   (unsigned)res.count,
                   res.mean_us,
                   (unsigned)res.max_us);
        }
    }
#else
    printf("profiling is disabled in this build\n");
#endif
}

static void cmd_profiling_reset(const command_t *command)
{
    (void)command;
    profiling_reset();
    printf("profiling reset\n");
}

static void cmd_led_enable(const command_t *command)
{
    (void)command;
    led_task_set_state(LED_STATE_ON);
    print_led_state();
}

static void cmd_led_disable(const command_t *command)
{
    (void)command;
    led_task_set_state(LED_STATE_OFF);
    print_led_state();
}

static void cmd_led_blink(const command_t *command)
{
    (void)command;
    led_task_set_state(LED_STATE_BLINK);
    print_led_state();
}

static void cmd_led_period(const command_t *command)
{
    uint32_t period_ms;

    if (command->argc != 1 ||
        !parse_u32(command->argv[0], &period_ms))
    {
        printf("error: usage led_period <period_ms>\n");
        return;
    }

    if (!led_task_set_period_ms(period_ms))
    {
        printf("error: period_ms must be greater than 0\n");
        return;
    }

    print_led_state();
}

static void cmd_button(const command_t *command)
{
    (void)command;

    const char *state_str =
        button_task_is_pressed() ? "pressed" : "released";

    printf("button: %s, presses %u\n",
           state_str,
           (unsigned)button_task_get_press_count());
}

static void cmd_pi_start(const command_t *command)
{
    uint32_t terms = 1000000;

    if (command->argc > 1)
    {
        printf("error: usage pi_start [terms]\n");
        return;
    }

    if (command->argc == 1)
    {
        if (!parse_u32(command->argv[0], &terms))
        {
            printf("error: usage pi_start [terms]\n");
            return;
        }
    }

    if (terms == 0)
    {
        printf("error: terms must be greater than 0\n");
        return;
    }

    if (pi_task_start(terms))
    {
        printf("pi: started, %u terms\n", (unsigned)terms);
    }
    else
    {
        printf("error: pi is busy\n");
    }
}

static void cmd_pi(const command_t *command)
{
    (void)command;

    pi_state_t state = pi_task_get_state();

    if (state == PI_STATE_NOT_STARTED)
    {
        printf("pi: not started\n");
    }
    else if (state == PI_STATE_CALCULATING)
    {
        printf("pi: running\n");
    }
    else
    {
        double val;
        uint64_t time_ms;

        pi_task_get_result(&val, &time_ms);

        printf("pi: %.9f in %llu ms\n",
               val,
               (unsigned long long)time_ms);
    }
}

static void print_edge(
    platform_line_mode_t mode,
    bool ok,
    uint32_t rise_us,
    uint32_t fall_us)
{
    const char *mode_str =
        (mode == PLATFORM_LINE_PUSH_PULL) ? "pp" : "od";

    if (!ok)
    {
        printf("edge %s: timeout\n", mode_str);
        return;
    }

    printf("edge %s: rise %.1f ms, fall %.1f ms\n",
           mode_str,
           (double)rise_us / 1000.0,
           (double)fall_us / 1000.0);
}

static void cmd_edge(const command_t *command)
{
    if (command->argc != 1)
    {
        printf("error: usage edge pp|od\n");
        return;
    }

    platform_line_mode_t mode;

    if (strcmp(command->argv[0], "pp") == 0)
    {
        mode = PLATFORM_LINE_PUSH_PULL;
    }
    else if (strcmp(command->argv[0], "od") == 0)
    {
        mode = PLATFORM_LINE_OPEN_DRAIN;
    }
    else
    {
        printf("error: usage edge pp|od\n");
        return;
    }

    if (!edge_task_start(mode, print_edge))
    {
        printf("error: edge is busy\n");
        return;
    }
}

static void print_bytes(const uint8_t *data, size_t size)
{
    for (size_t i = 0; i < size; i++)
    {
        unsigned char c = data[i];
        putchar(isprint(c) ? c : '.');
    }
}

static void print_errors(uint32_t errors)
{
    if (errors == 0)
    {
        printf("err: none");
        return;
    }

    printf("err:");

    if (errors & PLATFORM_UART_FE) printf(" FE");
    if (errors & PLATFORM_UART_PE) printf(" PE");
    if (errors & PLATFORM_UART_BE) printf(" BE");
    if (errors & PLATFORM_UART_OE) printf(" OE");
}

static void cmd_loop(const command_t *command)
{
    if (command->argc != 1)
    {
        printf("error: usage loop internal|pins\n");
        return;
    }

    bool internal;

    if (strcmp(command->argv[0], "internal") == 0)
    {
        internal = true;
    }
    else if (strcmp(command->argv[0], "pins") == 0)
    {
        internal = false;
    }
    else
    {
        printf("error: usage loop internal|pins\n");
        return;
    }

    platform_uart_loop_set(internal);
    printf("loop: %s\n", internal ? "internal" : "pins");
}

static void print_echo(const uint8_t *data, size_t size, uint32_t errors)
{
    printf("rx: ");
    print_bytes(data, size);
    printf(" ");
    print_errors(errors);
    printf("\n");
}

static void cmd_echo(const command_t *command)
{
    if (command->argc != 1)
    {
        printf("error: usage echo <text>\n");
        return;
    }

    size_t len = strlen(command->argv[0]);

    if (len > ECHO_MAX)
    {
        printf("error: text longer than 32\n");
        return;
    }

    if (!uart_task_start(
            PLATFORM_UART0,
            PLATFORM_UART0,
            (const uint8_t *)command->argv[0],
            len,
            print_echo))
    {
        printf("error: uart is busy\n");
    }
}

static void print_link_back(const uint8_t *data, size_t size, uint32_t errors)
{
    printf("1->0: ");
    print_bytes(data, size);
    printf(" ");
    print_errors(errors);
    printf("\n");
}

static void print_link_forth(const uint8_t *data, size_t size, uint32_t errors)
{
    printf("0->1: ");
    print_bytes(data, size);
    printf(" ");
    print_errors(errors);
    printf("\n");

    uart_task_start(
        PLATFORM_UART1,
        PLATFORM_UART0,
        data,
        size,
        print_link_back
    );
}

static void cmd_link(const command_t *command)
{
    if (command->argc != 1)
    {
        printf("error: usage link <text>\n");
        return;
    }

    size_t len = strlen(command->argv[0]);

    if (len > ECHO_MAX)
    {
        printf("error: text longer than 32\n");
        return;
    }

    if (!uart_task_start(
            PLATFORM_UART0,
            PLATFORM_UART1,
            (const uint8_t *)command->argv[0],
            len,
            print_link_forth))
    {
        printf("error: uart is busy\n");
    }
}

static void cmd_baud_shift(const command_t *command)
{
    int32_t percent;

    if (command->argc != 1 ||
        !parse_i32(command->argv[0], &percent))
    {
        printf("error: usage baud_shift <percent>\n");
        return;
    }

    if (percent < -50 || percent > 50)
    {
        printf("error: percent must be -50..50\n");
        return;
    }

    uint32_t baud =
        (uint32_t)((115200LL * (100 + percent)) / 100);

    uint32_t actual = platform_uart_baud_set(PLATFORM_UART1, baud);

    printf("baud_shift: uart1 %u baud\n", (unsigned)actual);
}

static void print_text(const uint8_t *data, size_t size, uint32_t errors)
{
    printf("text: %u chars ", (unsigned)size);
    print_bytes(data, size);
    printf(" ");
    print_errors(errors);
    printf("\n");
}

static void cmd_text(const command_t *command)
{
    (void)command;

    if (!uart_task_start(
            PLATFORM_UART1,
            PLATFORM_UART0,
            (const uint8_t *)text_line,
            strlen(text_line),
            print_text))
    {
        printf("error: uart is busy\n");
    }
}

static bool parity_from_str(const char *text, platform_parity_t *parity)
{
    if (strcmp(text, "none") == 0)
    {
        *parity = PLATFORM_PARITY_NONE;
        return true;
    }

    if (strcmp(text, "even") == 0)
    {
        *parity = PLATFORM_PARITY_EVEN;
        return true;
    }

    if (strcmp(text, "odd") == 0)
    {
        *parity = PLATFORM_PARITY_ODD;
        return true;
    }

    return false;
}

static void cmd_parity(const command_t *command)
{
    platform_parity_t p0;
    platform_parity_t p1;

    if (command->argc != 2 ||
        !parity_from_str(command->argv[0], &p0) ||
        !parity_from_str(command->argv[1], &p1))
    {
        printf("error: usage parity none|even|odd none|even|odd\n");
        return;
    }

    platform_uart_parity_set(PLATFORM_UART0, p0);
    platform_uart_parity_set(PLATFORM_UART1, p1);

    printf("parity: uart0 %s, uart1 %s\n",
           command->argv[0],
           command->argv[1]);
}

static void print_block(const uint8_t *data, size_t size, uint32_t errors)
{
    platform_uart_rx_irq_set(false);

    bool match = false;

    if (size > 0 && size <= BLOCK_SIZE)
    {
        match = (memcmp(data, block_data, size) == 0);
    }

    printf("block %s: %u/%u %s, ",
           block_mode,
           (unsigned)size,
           BLOCK_SIZE,
           match ? "match" : "mismatch");

    print_errors(errors);
    printf("\n");
}

static void cmd_block(const command_t *command)
{
    if (command->argc != 1)
    {
        printf("error: usage block irq|poll\n");
        return;
    }

    bool irq_on;

    if (strcmp(command->argv[0], "irq") == 0)
    {
        irq_on = true;
        block_mode = "irq";
    }
    else if (strcmp(command->argv[0], "poll") == 0)
    {
        irq_on = false;
        block_mode = "poll";
    }
    else
    {
        printf("error: usage block irq|poll\n");
        return;
    }

    for (uint32_t i = 0; i < BLOCK_SIZE; i++)
    {
        block_data[i] = (uint8_t)i;
    }

    platform_uart_rx_irq_set(irq_on);

    if (!uart_task_start(
            PLATFORM_UART1,
            PLATFORM_UART0,
            block_data,
            BLOCK_SIZE,
            print_block))
    {
        platform_uart_rx_irq_set(false);
        printf("error: uart is busy\n");
    }
}

static void print_scope_rx(const uint8_t *data, size_t size, uint32_t errors)
{
    if (size > UART_TASK_MAX)
    {
        size = UART_TASK_MAX;
    }

    memcpy(scope_rx_data, data, size);
    scope_rx_size = size;
    scope_rx_errors = errors;
}

static void print_scope(
    const uint16_t *samples,
    uint32_t count,
    uint32_t time_us)
{
    (void)time_us;

    platform_uart_baud_set(PLATFORM_UART0, 115200);
    platform_uart_baud_set(PLATFORM_UART1, 115200);

    printf("scope: %u samples, %u Hz, %u baud, uart1 ",
           (unsigned)count,
           (unsigned)PLATFORM_SAMPLE_RATE_HZ,
           (unsigned)scope_baud);

    print_bytes(scope_rx_data, scope_rx_size);
    printf(" ");
    print_errors(scope_rx_errors);
    printf("\n");

    for (uint32_t i = 0; i < count; i++)
    {
        printf("%u", (unsigned)samples[i]);

        if ((i % 16 == 15) || (i + 1 == count))
        {
            printf("\n");
        }
        else
        {
            printf(" ");
        }
    }

    printf("scope: end\n");
}

static void cmd_scope(const command_t *command)
{
    uint32_t baud;

    if (command->argc != 2 ||
        !parse_u32(command->argv[0], &baud))
    {
        printf("error: usage scope <baud> <text>\n");
        return;
    }

    const char *text = command->argv[1];
    size_t len = strlen(text);

    if (baud < SCOPE_BAUD_MIN || baud > 115200 ||
        len == 0 || len > SCOPE_TEXT_MAX)
    {
        printf("error: usage scope <baud> <text>\n");
        return;
    }

    scope_baud = baud;
    scope_rx_size = 0;
    scope_rx_errors = 0;

    platform_uart_baud_set(PLATFORM_UART0, baud);
    platform_uart_baud_set(PLATFORM_UART1, baud);

    if (!block_task_start(SCOPE_SAMPLES, print_scope))
    {
        platform_uart_baud_set(PLATFORM_UART0, 115200);
        platform_uart_baud_set(PLATFORM_UART1, 115200);
        printf("error: adc busy\n");
        return;
    }

    if (!uart_task_start(
            PLATFORM_UART0,
            PLATFORM_UART1,
            (const uint8_t *)text,
            len,
            print_scope_rx))
    {
        printf("error: uart is busy\n");
    }
}

const api_command_t api_commands[] = {
    { "info", "device passport", cmd_info },
    { "uptime", "time since reset", cmd_uptime },
    { "profiling", "superloop profiling", cmd_profiling },
    { "profiling_reset", "reset profiling", cmd_profiling_reset },
    { "led_enable", "turn led on", cmd_led_enable },
    { "led_disable", "turn led off", cmd_led_disable },
    { "led_blink", "make led blink", cmd_led_blink },
    { "led_period", "set led period: led_period <ms>", cmd_led_period },
    { "button", "button state and presses", cmd_button },
    { "pi_start", "start pi calculation: pi_start [terms]", cmd_pi_start },
    { "pi", "pi calculation result", cmd_pi },
    { "edge", "rise and fall of the RC line: edge pp|od", cmd_edge },
    { "loop", "UART0 loopback: loop internal|pins", cmd_loop },
    { "echo", "text through UART0 and back: echo <text>", cmd_echo },
    { "link", "text from UART0 to UART1 and back: link <text>", cmd_link },
    { "baud_shift", "shift UART1 baud rate: baud_shift <percent>", cmd_baud_shift },
    { "text", "32 characters from UART1 to UART0", cmd_text },
    { "parity", "parity of UART0 and UART1: parity <rx> <tx>", cmd_parity },
    { "block", "64 bytes from UART1 to UART0: block irq|poll", cmd_block },
    { "scope", "UART0 line on ADC: scope <baud> <text>", cmd_scope }
};

const uint32_t api_command_count =
    sizeof(api_commands) / sizeof(api_commands[0]);