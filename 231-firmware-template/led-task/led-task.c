#include "led-task.h"
#include "pico/stdlib.h"
#include "hardware/gpio.h"

#define LED_PIN 25

static led_state_t led_state = LED_STATE_BLINK;
static uint32_t period_ms = 1000;
static uint64_t last_toggle_us = 0;


static bool period_elapsed(uint64_t *last_us, uint64_t period_us)
{
    uint64_t now = time_us_64();
    if (now - *last_us >= period_us)
    {
        *last_us += period_us;
        if (now - *last_us >= period_us) {
            *last_us = now;
        }
        return true;
    }
    return false;
}

static void led_set_output(bool on)
{
    gpio_put(LED_PIN, on);
}

void led_task_init(void)
{
    gpio_init(LED_PIN);
    gpio_set_dir(LED_PIN, GPIO_OUT);
    led_task_set_state(LED_STATE_BLINK);
}

void led_task_set_state(led_state_t state)
{
    led_state = state;
    
  
    if (state == LED_STATE_OFF) {
        led_set_output(false);
    } 
    else if (state == LED_STATE_ON) {
        led_set_output(true);
    } 
    else if (state == LED_STATE_BLINK) {
            last_toggle_us = time_us_64() - ((uint64_t)period_ms * 1000 / 2);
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
            if (period_elapsed(&last_toggle_us, (uint64_t)period_ms * 1000 / 2)) {
                bool current = gpio_get(LED_PIN);
                led_set_output(!current);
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