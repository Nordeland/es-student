#pragma once

#include <stdint.h>
#include <stdbool.h>

#define STREAM_SYNC_WORD 0x5aa5

typedef void (*stream_frame_callback_t)(
    const uint16_t *samples,
    uint32_t count,
    uint32_t frame_no,
    uint32_t bits
);

typedef enum {
    STREAM_IDLE,
    STREAM_RUN
} stream_state_t;

void stream_task_init(stream_frame_callback_t callback);
void stream_task_handle(void);
bool stream_task_start(uint32_t bits);
void stream_task_stop(void);
bool stream_task_is_running(void);

uint32_t stream_task_frames(void);
uint32_t stream_task_samples(void);
uint32_t stream_task_overruns(void);