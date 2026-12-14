#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef void (*telemetry_callback_t)(uint64_t time_us, float voltage, float temp);

typedef enum {
    IDLE,
    RUN
} telemetry_state_t;

void telemetry_task_init(telemetry_callback_t callback);
void telemetry_task_handle(void);
bool telemetry_task_start(uint32_t period_ms);
void telemetry_task_stop(void);
bool telemetry_task_is_running(void);