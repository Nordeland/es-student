#include "button-task.h"
#include <systime/systime.h>
#include <stddef.h>
#include <platform/platform.h>

#define DEBOUNCE_US 20000

typedef enum {
    BTN_RELEASED,
    BTN_PRESS_WAIT,
    BTN_PRESSED,
    BTN_RELEASE_WAIT
} button_state_t;

static button_state_t state = BTN_RELEASED;
static uint64_t last_change_us = 0;
static uint32_t press_count = 0;
static button_task_callback_t press_callback = NULL;

void button_task_init(button_task_callback_t on_press)
{
    state = BTN_RELEASED;
    last_change_us = 0;
    press_count = 0;
    press_callback = on_press;
}

void button_task_handle(void)
{
    bool pin_pressed = platform_button_read();
    uint64_t now_us = systime_us();

    switch (state) {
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
                if (press_callback != NULL) {
                    press_callback();
                }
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