#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    PI_STATE_NOT_STARTED,
    PI_STATE_CALCULATING,
    PI_STATE_DONE
} pi_state_t;

bool pi_task_start(uint32_t terms);
void pi_task_handle(void);
void pi_task_get_result(double *pi_value, uint64_t *time_ms);
pi_state_t pi_task_get_state(void);