#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef void (*block_callback_t)(
    const uint16_t *samples,
    uint32_t count,
    uint32_t time_us
);

bool block_task_start(uint32_t count, block_callback_t callback);
void block_task_handle(void);
bool block_task_is_running(void);