#include "button-task.h"
#include "led-task.h"
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "led-task.h"

#define BUTTON_PIN 15
#define DEBOUNCE_MS 20
#define DEBOUNCE_US (DEBOUNCE_MS * 1000)

typedef enum {
    BTN_RELEASED,
    BTN_PRESS_WAIT,
    BTN_PRESSED,
    BTN_RELEASE_WAIT
} button_state_t;

static button_state_t state = BTN_RELEASED;
static uint64_t last_change_us = 0;
static uint32_t press_count = 0;

void button_task_init(void)
{
    gpio_init(BUTTON_PIN);
    gpio_set_dir(BUTTON_PIN, GPIO_IN);
    gpio_pull_up(BUTTON_PIN);
    state = BTN_RELEASED;
    press_count = 0;
}

void button_task_handle(void)
{
    
    bool pin_pressed = (gpio_get(BUTTON_PIN) == 0);
    uint64_t now_us = time_us_64();

    switch (state)
    {
        case BTN_RELEASED:
            if (pin_pressed) {
                last_change_us = now_us;
                state = BTN_PRESS_WAIT;
            }
            break;

        case BTN_PRESS_WAIT:
            if (!pin_pressed) {
                state = BTN_RELEASED;
            } else if (now_us - last_change_us >= DEBOUNCE_US) {
                state = BTN_PRESSED;
                press_count++;
                led_task_next_state();
            }
            break;

        case BTN_PRESSED:
            if (!pin_pressed) {
                last_change_us = now_us;
                state = BTN_RELEASE_WAIT;
            }
            break;

        case BTN_RELEASE_WAIT:
            if (pin_pressed) {
                state = BTN_PRESSED; 
            } else if (now_us - last_change_us >= DEBOUNCE_US) {
                state = BTN_RELEASED;
            }
            break;
    }
}

bool button_task_is_pressed(void)
{

    return (state == BTN_PRESSED || state == BTN_RELEASE_WAIT);
}

uint32_t button_task_get_press_count(void)
{
    return press_count;
}
