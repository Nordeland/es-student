#include <led-task/led-task.h>
#include <platform/platform.h>
#include <systime/systime.h>

static led_state_t led_state = LED_STATE_BLINK;
static uint32_t period_ms = 1000;
static uint64_t last_toggle_us = 0;

void led_task_init(void)
{
    led_task_set_state(LED_STATE_BLINK);
}

void led_task_set_state(led_state_t state)
{
    led_state = state;
    if (state == LED_STATE_OFF) {
        platform_led_set(false);
    } 
    else if (state == LED_STATE_ON) {
        platform_led_set(true);
    } 
    else if (state == LED_STATE_BLINK) {
        last_toggle_us = systime_us() - ((uint64_t)period_ms * 1000 / 2);
    }
}

void led_task_handle(void)
{
    switch (led_state)
    {
        case LED_STATE_OFF:
        case LED_STATE_ON:
            break;
        case LED_STATE_BLINK:
            if (systime_period_elapsed(&last_toggle_us, (uint64_t)period_ms * 1000 / 2)) {
                bool current = platform_led_get();
                platform_led_set(!current);
            }
            break;
    }
}

bool led_task_set_period_ms(uint32_t new_period_ms)
{
    if (new_period_ms == 0) return false;
    period_ms = new_period_ms;
    return true;
}

uint32_t led_task_get_period_ms(void)
{
    return period_ms;
}

led_state_t led_task_get_state(void)
{
    return led_state;
}

void led_task_next_state(void)
{
    if (led_state == LED_STATE_OFF) {
        led_task_set_state(LED_STATE_ON);
    } else if (led_state == LED_STATE_ON) {
        led_task_set_state(LED_STATE_BLINK);
    } else {
        led_task_set_state(LED_STATE_OFF);
    }
}

void led_task_next_period(void)
{
    if (period_ms == 250) {
        period_ms = 500;
    } else if (period_ms == 500) {
        period_ms = 1000;
    } else {
        period_ms = 250;
    }
    
    if (led_state == LED_STATE_BLINK) {
        last_toggle_us = systime_us() - ((uint64_t)period_ms * 1000 / 2);
    }
}

void led_task_blink(void)
{
    led_task_set_state(LED_STATE_BLINK);
}