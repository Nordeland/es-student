#include "stream-task.h"
#include <platform/platform.h>
#include <stddef.h>

static stream_frame_callback_t frame_callback = NULL;
static stream_state_t state = STREAM_IDLE;
static uint32_t frame_no = 0;
static uint32_t frames = 0;
static uint32_t samples = 0;
static uint32_t bits = 16;

void stream_task_init(stream_frame_callback_t callback)
{
    frame_callback = callback;
    state = STREAM_IDLE;
}

bool stream_task_start(uint32_t new_bits)
{
    if (state == STREAM_RUN) {
        return false;
    }

    if (new_bits != 8 && new_bits != 16) {
        return false;
    }

    if (!platform_stream_start()) {
        return false;
    }

    bits = new_bits;
    frame_no = 0;
    frames = 0;
    samples = 0;
    state = STREAM_RUN;
    return true;
}

void stream_task_stop(void)
{
    if (state == STREAM_RUN) {
        platform_stream_stop();
        state = STREAM_IDLE;
    }
}

bool stream_task_is_running(void)
{
    return state == STREAM_RUN;
}

void stream_task_handle(void)
{
    if (state != STREAM_RUN || frame_callback == NULL) {
        return;
    }

    const uint16_t *buf;
    uint32_t count;

    if (platform_stream_get_ready(&buf, &count)) {
        uint32_t no = frame_no;
        frame_no++;
        frame_callback(buf, count, no, bits);
        frames++;
        samples += count;
    }
}

uint32_t stream_task_frames(void)
{
    return frames;
}

uint32_t stream_task_samples(void)
{
    return samples;
}

uint32_t stream_task_overruns(void)
{
    return platform_stream_overruns();
}