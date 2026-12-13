#include "button-task.h"
#include <systime/systime.h>
#include <stddef.h>

#define DEBOUNCE_US 20000
#define LONG_PRESS_US 1000000
#define NUM_BUTTONS 2

typedef enum {
    BTN_RELEASED,
    BTN_PRESS_WAIT,
    BTN_PRESSED,
    BTN_RELEASE_WAIT
} button_state_t;

typedef struct {
    button_state_t state;
    uint64_t last_change_us;
    uint32_t press_count;
    button_task_callback_t press_callback;
    button_task_callback_t long_press_callback;
    uint64_t press_start_us;
    bool long_press_reported;
} button_context_t;

static button_context_t buttons[NUM_BUTTONS];

void button_task_init(platform_button_t button, button_task_callback_t on_press, button_task_callback_t on_long_press)
{
    if (button >= NUM_BUTTONS) return;
    buttons[button].state = BTN_RELEASED;
    buttons[button].last_change_us = 0;
    buttons[button].press_count = 0;
    buttons[button].press_callback = on_press;
    buttons[button].long_press_callback = on_long_press;
    buttons[button].long_press_reported = false;
}

void button_task_handle(void)
{
    uint64_t now_us = systime_us();

    for (int i = 0; i < NUM_BUTTONS; i++)
    {
        bool pin_pressed = platform_button_read((platform_button_t)i);
        button_context_t *btn = &buttons[i];

        switch (btn->state)
        {
            case BTN_RELEASED:
                if (pin_pressed) {
                    btn->last_change_us = now_us;
                    btn->state = BTN_PRESS_WAIT;
                }
                break;

            case BTN_PRESS_WAIT:
                if (!pin_pressed) {
                    btn->state = BTN_RELEASED; 
                } else if (now_us - btn->last_change_us >= DEBOUNCE_US) {
                    btn->state = BTN_PRESSED;
                    btn->press_count++;
                    btn->press_start_us = now_us;
                    btn->long_press_reported = false;
                    
                   
                    if (btn->long_press_callback == NULL) {
                        if (btn->press_callback != NULL) btn->press_callback();
                    }
                }
                break;

            case BTN_PRESSED:
                
                if (btn->long_press_callback != NULL && !btn->long_press_reported) {
                    if (now_us - btn->press_start_us >= LONG_PRESS_US) {
                        btn->long_press_callback();
                        btn->long_press_reported = true;
                    }
                }
                
                if (!pin_pressed) {
                    btn->last_change_us = now_us;
                    btn->state = BTN_RELEASE_WAIT;
                }
                break;

            case BTN_RELEASE_WAIT:
                if (pin_pressed) {
                    btn->state = BTN_PRESSED; 
                } else if (now_us - btn->last_change_us >= DEBOUNCE_US) {
                    btn->state = BTN_RELEASED;
                    
                    
                    if (btn->long_press_callback != NULL && !btn->long_press_reported) {
                        if (btn->press_callback != NULL) btn->press_callback();
                    }
                }
                break;
        }
    }
}

bool button_task_is_pressed(platform_button_t button)
{
    if (button >= NUM_BUTTONS) return false;
    return (buttons[button].state == BTN_PRESSED || buttons[button].state == BTN_RELEASE_WAIT);
}

uint32_t button_task_get_press_count(platform_button_t button)
{
    if (button >= NUM_BUTTONS) return 0;
    return buttons[button].press_count;
}