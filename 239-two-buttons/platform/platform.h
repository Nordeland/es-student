#pragma once
#include <stdbool.h>

typedef enum {
    PLATFORM_BUTTON_1,
    PLATFORM_BUTTON_2
} platform_button_t;

void platform_init(void);
void platform_led_set(bool on);
bool platform_led_get(void);
bool platform_button_read(platform_button_t button);