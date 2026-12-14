#include "platform.h"
#include "pico/stdlib.h"
#include "pico/time.h"
#include "hardware/gpio.h"
#include "hardware/adc.h"
#include "hardware/dma.h"
#include "hardware/irq.h"

#define LED_PIN 25
#define BUTTON_PIN 15

#define ADC_PIN 26
#define ADC_CHANNEL 0

#define ADC_TEMP_CHANNEL 4

#define RC_CHARGE_PIN 22

#define ADC_VREF_V 3.3f
#define ADC_LEVELS 4096

static repeating_timer_t blink_timer;
static bool blink_running;
static volatile bool blink_on;
static volatile uint32_t blink_toggles;

typedef enum {
    ADC_FREE,
    ADC_CAPTURE,
    ADC_DMA_CAPTURE,
} adc_user_t;

static volatile adc_user_t adc_user;

static repeating_timer_t capture_timer;
static uint16_t capture_samples[PLATFORM_CAPTURE_MAX];
static uint32_t capture_times[PLATFORM_CAPTURE_MAX];
static volatile uint32_t capture_count;
static volatile uint32_t capture_period_us;
static volatile uint32_t capture_index;
static volatile uint32_t capture_handler_us;

static uint16_t dma_buffer[PLATFORM_BLOCK_MAX];
static int dma_chan = -1;
static volatile uint32_t dma_count = 0;
static volatile uint32_t dma_start_us = 0;
static volatile uint32_t dma_end_us = 0;
static volatile bool dma_done = false;

static bool on_blink(repeating_timer_t *timer)
{
    (void)timer;
    blink_on = !blink_on;
    gpio_put(LED_PIN, blink_on);
    blink_toggles++;
    return true;
}

static bool on_capture(repeating_timer_t *timer)
{
    (void)timer;
    uint32_t start_us = time_us_32();
    uint32_t idx = capture_index;

    capture_times[idx] = start_us;
    capture_samples[idx] = adc_read();
    capture_index = idx + 1;
    capture_handler_us += time_us_32() - start_us;

    if (capture_index < capture_count) {
        return true;
    }

    adc_user = ADC_FREE;
    return false;
}

static void dma_irq_handler(void)
{
    dma_hw->ints0 = 1u << dma_chan;

    dma_end_us = time_us_32();
    adc_run(false);
    adc_set_clkdiv(0.0f);
    adc_fifo_setup(false, false, 0, false, false);

    while (!adc_fifo_is_empty()) {
        (void)adc_fifo_get();
    }

    dma_done = true;
    adc_user = ADC_FREE;
}

bool platform_blink_start(uint32_t period_ms)
{
    if (period_ms < 10 || period_ms > 60000) {
        return false;
    }

    platform_blink_stop();
    blink_toggles = 0;

    blink_running = add_repeating_timer_ms(-(int32_t)period_ms, on_blink, NULL, &blink_timer);
    return blink_running;
}

uint32_t platform_blink_stop(void)
{
    if (blink_running) {
        cancel_repeating_timer(&blink_timer);
        blink_running = false;
    }

    blink_on = false;
    gpio_put(LED_PIN, 0);
    return blink_toggles;
}

bool platform_adc_busy(void)
{
    return adc_user != ADC_FREE;
}

bool platform_capture_start(uint32_t count, uint32_t period_us)
{
    if (adc_user != ADC_FREE || count == 0 || count > PLATFORM_CAPTURE_MAX || period_us == 0) {
        return false;
    }

    adc_select_input(ADC_CHANNEL);

    capture_count = count;
    capture_period_us = period_us;
    capture_index = 0;
    capture_handler_us = 0;
    adc_user = ADC_CAPTURE;

    if (!add_repeating_timer_us(-(int64_t)period_us, on_capture, NULL, &capture_timer)) {
        adc_user = ADC_FREE;
        return false;
    }
    return true;
}

bool platform_capture_done(void)
{
    return capture_count > 0 && capture_index >= capture_count;
}

void platform_capture_get(platform_capture_t *capture)
{
    uint32_t count = capture_count;

    capture->samples = capture_samples;
    capture->count = count;
    capture->period_us = capture_period_us;

    if (count > 1) {
        uint32_t min_int = UINT32_MAX;
        uint32_t max_int = 0;

        for (uint32_t i = 1; i < count; i++) {
            uint32_t dt = capture_times[i] - capture_times[i - 1];
            if (dt < min_int) min_int = dt;
            if (dt > max_int) max_int = dt;
        }

        capture->min_interval_us = min_int;
        capture->max_interval_us = max_int;

        uint32_t total_us = capture_times[count - 1] - capture_times[0];
        if (total_us > 0) {
            capture->handler_percent = (float)capture_handler_us * 100.0f / (float)total_us;
        } else {
            capture->handler_percent = 0.0f;
        }
    } else {
        capture->min_interval_us = 0;
        capture->max_interval_us = 0;
        capture->handler_percent = 0.0f;
    }
}

bool platform_dma_capture_start(uint32_t count)
{
    if (adc_user != ADC_FREE || count == 0 || count > PLATFORM_BLOCK_MAX) {
        return false;
    }

    if (dma_chan < 0) {
        dma_chan = dma_claim_unused_channel(true);
    }

    // Перенастраиваем канал каждый раз: это сбрасывает и write-адрес, и счётчик
    dma_channel_config cfg = dma_channel_get_default_config(dma_chan);
    channel_config_set_transfer_data_size(&cfg, DMA_SIZE_16);
    channel_config_set_read_increment(&cfg, false);
    channel_config_set_write_increment(&cfg, true);
    channel_config_set_dreq(&cfg, DREQ_ADC);
    channel_config_set_irq_quiet(&cfg, false);
    dma_channel_configure(dma_chan, &cfg, dma_buffer, &adc_hw->fifo, count, false);

    dma_count = count;
    dma_done = false;

    adc_select_input(ADC_CHANNEL);
    while (!adc_fifo_is_empty()) {
        (void)adc_fifo_get();
    }

    adc_fifo_setup(true, true, 1, false, false);
    adc_set_clkdiv((48000000.0f / ((float)PLATFORM_SAMPLE_RATE_HZ * 96.0f)) - 1.0f);

    dma_hw->ints0 = 1u << dma_chan;
    dma_channel_set_irq0_enabled(dma_chan, true);
    irq_set_exclusive_handler(DMA_IRQ_0, dma_irq_handler);
    irq_set_enabled(DMA_IRQ_0, true);

    dma_start_us = time_us_32();
    adc_user = ADC_DMA_CAPTURE;

    dma_channel_start(dma_chan);
    adc_run(true);

    return true;
}

bool platform_dma_capture_get(const uint16_t **samples, uint32_t *count, uint32_t *time_us)
{
    if (!dma_done) {
        return false;
    }

    *samples = dma_buffer;
    *count = dma_count;
    *time_us = dma_end_us - dma_start_us;
    return true;
}

void platform_init(void)
{
    stdio_init_all();

    gpio_init(LED_PIN);
    gpio_set_dir(LED_PIN, GPIO_OUT);

    gpio_init(BUTTON_PIN);
    gpio_set_dir(BUTTON_PIN, GPIO_IN);
    gpio_pull_up(BUTTON_PIN);

    gpio_init(RC_CHARGE_PIN);
    gpio_set_dir(RC_CHARGE_PIN, GPIO_OUT);
    gpio_put(RC_CHARGE_PIN, false);

    adc_init();
    adc_set_temp_sensor_enabled(true);
    adc_gpio_init(ADC_PIN);
}

void platform_led_set(bool on)
{
    gpio_put(LED_PIN, on);
}

bool platform_led_get(void)
{
    return gpio_get(LED_PIN);
}

bool platform_button_read(void)
{
    return (gpio_get(BUTTON_PIN) == 0);
}

float platform_voltage_read(void)
{
    adc_select_input(ADC_CHANNEL);
    return adc_read() * ADC_VREF_V / ADC_LEVELS;
}

float platform_temp_read(void)
{
    adc_select_input(ADC_TEMP_CHANNEL);
    uint16_t raw = adc_read();
    float voltage = raw * ADC_VREF_V / ADC_LEVELS;
    return 27.0f - (voltage - 0.706f) / 0.001721f;
}

void platform_rc_charge_set(bool on)
{
    gpio_put(RC_CHARGE_PIN, on);
}