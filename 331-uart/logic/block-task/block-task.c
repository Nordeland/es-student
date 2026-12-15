#include "block-task.h"
#include <platform/platform.h>
#include <stddef.h>

static block_callback_t callback = NULL;

bool block_task_start(uint32_t count, block_callback_t cb)
{
    if (callback != NULL)
    {
        return false;
    }

    if (!platform_block_start(count))
    {
        return false;
    }

    callback = cb;
    return true;
}

void block_task_handle(void)
{
    if (callback == NULL)
    {
        return;
    }

    const uint16_t *samples;
    uint32_t count;
    uint32_t time_us;

    if (!platform_block_get(&samples, &count, &time_us))
    {
        return;
    }

    block_callback_t cb = callback;
    callback = NULL;
    cb(samples, count, time_us);
}

bool block_task_is_running(void)
{
    return callback != NULL;
}