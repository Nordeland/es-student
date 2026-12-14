#include "telemetry-task.h"
#include <systime/systime.h>
#include <platform/platform.h>
#include <stddef.h>

static telemetry_callback_t print_callback = NULL;
static telemetry_state_t state = IDLE;
static uint32_t current_period_ms = 100;
static uint64_t last_send_us = 0;

void telemetry_task_init(telemetry_callback_t callback)
{
    print_callback = callback;
    state = IDLE;
}

bool telemetry_task_start(uint32_t period_ms)
{
    if (period_ms < 10) return false;

    current_period_ms = period_ms;
    state = RUN;
    last_send_us = systime_us();
    return true;
}

void telemetry_task_stop(void)
{
    state = IDLE;
}

bool telemetry_task_is_running(void)
{
    return state == RUN;
}

void telemetry_task_handle(void)
{
    if (state != RUN || print_callback == NULL) return;

    uint64_t period_us = (uint64_t)current_period_ms * 1000ULL;

    if (systime_period_elapsed(&last_send_us, period_us)) {
        float v = platform_voltage_read();
        float t = platform_temp_read();
        print_callback(systime_us(), v, t);
    }
}