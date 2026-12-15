#include "edge-task.h"
#include <systime/systime.h>
#include <stddef.h>

#define EMPTY_V 0.05f
#define RISE_V 2.0f
#define FULL_V 3.2f
#define FALL_V 1.3f
#define TIMEOUT_US 2000000u

typedef enum {
    EDGE_IDLE,
    EDGE_DISCHARGE,
    EDGE_RISE,
    EDGE_CHARGE,
    EDGE_FALL
} edge_state_t;

static edge_state_t state = EDGE_IDLE;
static platform_line_mode_t line_mode = PLATFORM_LINE_PUSH_PULL;
static edge_task_callback_t done_callback = NULL;

static uint64_t phase_start_us = 0;
static uint32_t rise_time_us = 0;
static uint32_t fall_time_us = 0;

static void edge_finish(bool ok)
{
    edge_task_callback_t cb = done_callback;
    done_callback = NULL;
    state = EDGE_IDLE;

    if (cb != NULL) {
        cb(line_mode, ok, rise_time_us, fall_time_us);
    }
}

bool edge_task_start(
    platform_line_mode_t mode,
    edge_task_callback_t on_done)
{
    if (state != EDGE_IDLE) {
        return false;
    }

    line_mode = mode;
    done_callback = on_done;
    rise_time_us = 0;
    fall_time_us = 0;

    platform_line_set(line_mode, false);
    phase_start_us = systime_us();
    state = EDGE_DISCHARGE;

    return true;
}

void edge_task_handle(void)
{
    if (state == EDGE_IDLE) {
        return;
    }

    uint64_t now = systime_us();

    if (now - phase_start_us > TIMEOUT_US) {
        edge_finish(false);
        return;
    }

    float v = platform_voltage_read();

    switch (state)
    {
        case EDGE_DISCHARGE:
            if (v < EMPTY_V) {
                platform_line_set(line_mode, true);
                phase_start_us = now;
                state = EDGE_RISE;
            }
            break;

        case EDGE_RISE:
            if (v > RISE_V) {
                rise_time_us = (uint32_t)(now - phase_start_us);
                phase_start_us = now;
                state = EDGE_CHARGE;
            }
            break;

        case EDGE_CHARGE:
            if (v > FULL_V) {
                platform_line_set(line_mode, false);
                phase_start_us = now;
                state = EDGE_FALL;
            }
            break;

        case EDGE_FALL:
            if (v < FALL_V) {
                fall_time_us = (uint32_t)(now - phase_start_us);
                edge_finish(true);
            }
            break;

        default:
            break;
    }
}