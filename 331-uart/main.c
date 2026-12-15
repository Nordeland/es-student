#include "api/api.h"
#include <stdio-text-protocol/stdio-text-protocol.h>
#include "led-task/led-task.h"
#include "button-task/button-task.h"
#include "pi-task/pi-task.h"
#include "edge-task/edge-task.h"
#include "uart-task/uart-task.h"
#include "block-task/block-task.h"
#include <profiling/profiling.h>
#include <logging/log.h>
#include "platform/platform.h"
#include "firmware.h"

typedef enum {
    STOPWATCH_LOOP,
    STOPWATCH_COMMAND,
    STOPWATCH_LED,
    STOPWATCH_BUTTON,
    STOPWATCH_PI,
    STOPWATCH_EDGE,
    STOPWATCH_UART,
    STOPWATCH_BLOCK
} stopwatch_id_t;

int main(void)
{
    platform_init();

    led_task_init();
    button_task_init(led_task_next_state);
    stdio_text_protocol_init();

    profiling_stopwatch_init(STOPWATCH_LOOP, "loop");
    profiling_stopwatch_init(STOPWATCH_COMMAND, "command");
    profiling_stopwatch_init(STOPWATCH_LED, "led");
    profiling_stopwatch_init(STOPWATCH_BUTTON, "button");
    profiling_stopwatch_init(STOPWATCH_PI, "pi");
    profiling_stopwatch_init(STOPWATCH_EDGE, "edge");
    profiling_stopwatch_init(STOPWATCH_UART, "uart");
    profiling_stopwatch_init(STOPWATCH_BLOCK, "block");

    LOG_INF("%s %s\n", FIRMWARE_NAME, FIRMWARE_VERSION);

    while (1)
    {
        profiling_start(STOPWATCH_LOOP);

        profiling_start(STOPWATCH_LED);
        led_task_handle();
        profiling_stop(STOPWATCH_LED);

        profiling_start(STOPWATCH_BUTTON);
        button_task_handle();
        profiling_stop(STOPWATCH_BUTTON);

        profiling_start(STOPWATCH_PI);
        pi_task_handle();
        profiling_stop(STOPWATCH_PI);

        profiling_start(STOPWATCH_EDGE);
        edge_task_handle();
        profiling_stop(STOPWATCH_EDGE);

        profiling_start(STOPWATCH_UART);
        uart_task_handle();
        profiling_stop(STOPWATCH_UART);

        profiling_start(STOPWATCH_BLOCK);
        block_task_handle();
        profiling_stop(STOPWATCH_BLOCK);

        profiling_start(STOPWATCH_COMMAND);
        const command_t *command = stdio_text_protocol_handle();
        if (command != NULL)
        {
            api_handle(command);
        }
        profiling_stop(STOPWATCH_COMMAND);

        profiling_stop(STOPWATCH_LOOP);
    }
}