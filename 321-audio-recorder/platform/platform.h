
    
  
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define PLATFORM_SAMPLE_RATE_HZ 44100
#define PLATFORM_BLOCK_MAX 8192
#define PLATFORM_CAPTURE_MAX 2000
#define STREAM_FRAME_SAMPLES 512

void platform_init(void);
void platform_led_set(bool on);
bool platform_led_get(void);
bool platform_button_read(void);
float platform_voltage_read(void);
float platform_adc_volts(uint16_t code);
float platform_temp_read(void);
void platform_rc_charge_set(bool on);

bool platform_blink_start(uint32_t period_ms);
uint32_t platform_blink_stop(void);

bool platform_adc_busy(void);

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

bool platform_stream_start(void);
void platform_stream_stop(void);
bool platform_stream_get_ready(const uint16_t **samples, uint32_t *count);
uint32_t platform_stream_overruns(void);

void platform_write(const uint8_t *data, uint32_t len);

bool platform_tone_set(uint32_t freq_hz);

bool platform_watchdog_enable(uint32_t timeout_ms);
void platform_watchdog_update(void);
bool platform_reset_was_watchdog(void);
uint32_t platform_watchdog_restarts(void);

