#include "telemetry-task.h"
#include <systime/systime.h>
#include <platform/platform.h>
#include <stddef.h>

static telemetry_callback_t print_callback = NULL;
static bool is_running = false;
static uint32_t current_period_ms = 100;
static uint64_t last_send_us = 0;

void telemetry_task_init(telemetry_callback_t callback) 
{
    print_callback = callback;
    is_running = false;
}

bool telemetry_task_start(uint32_t period_ms) 
{
    if (period_ms < 10) return false;
    
    current_period_ms = period_ms;
    is_running = true;
    last_send_us = systime_us() - ((uint64_t)period_ms * 1000); 
    return true;
}

void telemetry_task_stop(void) 
{
    is_running = false;
}

void telemetry_task_handle(void) 
{
    if (!is_running || print_callback == NULL) return;

    uint64_t now_us = systime_us();
    
    if (now_us - last_send_us >= (uint64_t)current_period_ms * 1000) 
    {
       
        last_send_us += (uint64_t)current_period_ms * 1000;
        
        // Защита от отставания
        if (now_us - last_send_us >= (uint64_t)current_period_ms * 1000) {
            last_send_us = now_us;
        }

        float v = platform_voltage_read();
        float t = platform_temp_read();
        print_callback(now_us, v, t);
    }
}