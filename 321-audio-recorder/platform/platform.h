#pragma once

#include <stdbool.h>
#include <stdint.h>

#define PLATFORM_SAMPLE_RATE_HZ 44100
#define PLATFORM_BLOCK_MAX 8192

void platform_init(void);
void platform_led_set(bool on);
bool platform_led_get(void);
bool platform_button_read(void);
float platform_voltage_read(void);
float platform_temp_read(void);
void platform_rc_charge_set(bool on);

bool platform_blink_start(uint32_t period_ms);
uint32_t platform_blink_stop(void);

bool platform_adc_busy(void);

#define PLATFORM_CAPTURE_MAX 2000
bool platform_capture_start(uint32_t count, uint32_t period_us);
bool platform_capture_done(void);

typedef struct {
    const uint16_t *samples;
    uint32_t count;
    uint32_t period_us;
    uint32_t min_interval_us;
    uint32_t max_interval_us;
    float handler_percent;
} platform_capture_t;

void platform_capture_get(platform_capture_t *capture);

bool platform_dma_capture_start(uint32_t count);
bool platform_dma_capture_get(const uint16_t **samples, uint32_t *count, uint32_t *time_us);