#include <pi-task/pi-task.h>
#include "pico/stdlib.h"
#include <systime/systime.h>


#define PI_TERMS_PER_CALL 100

static pi_state_t state = PI_STATE_NOT_STARTED;
static double sum = 0.0;
static double sign = 1.0;
static uint32_t pi_k = 0;
static uint32_t pi_terms = 0;
static uint64_t start_us = 0;
static uint64_t end_us = 0;

bool pi_task_start(uint32_t terms)
{
    if (state == PI_STATE_CALCULATING) {
        return false;
    }
    if (terms == 0) {
        return false;
    }
    
    pi_terms = terms;
    pi_k = 0;
    sum = 0.0;
    sign = 1.0;
    state = PI_STATE_CALCULATING;
    start_us = systime_us();
    return true;
}

void pi_task_handle(void)
{
    if (state != PI_STATE_CALCULATING) {
        return;
    }
    
    uint32_t end_k = pi_k + PI_TERMS_PER_CALL;
    if (end_k < pi_k) {
        end_k = UINT32_MAX;
    }
    if (end_k > pi_terms) {
        end_k = pi_terms;
    }
    
    for (uint32_t i = pi_k; i < end_k; i++) {
        sum += sign / (2.0 * i + 1.0);
        sign = -sign;
    }
    
    pi_k = end_k;
    
    if (pi_k >= pi_terms) {
        end_us = systime_us();
        state = PI_STATE_DONE;
    }
}

void pi_task_get_result(double *pi_value, uint64_t *time_ms)
{
    if (pi_value) *pi_value = sum * 4.0;
    if (time_ms) *time_ms = (end_us - start_us) / 1000;
}

pi_state_t pi_task_get_state(void)
{
    return state;
}