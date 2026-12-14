#include "platform.h"
#include "pico/stdlib.h"
#include "pico/time.h"
#include "pico/stdio.h"
#include "hardware/gpio.h"
#include "hardware/adc.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/pwm.h"
#include "hardware/clocks.h"
#include "hardware/watchdog.h"

#define LED_PIN 25
#define BUTTON_PIN 15

#define ADC_PIN 26
#define ADC_CHANNEL 0
#define ADC_TEMP_CHANNEL 4

#define RC_CHARGE_PIN 22

#define TONE_PIN 20
#define TONE_COUNT_HZ 1000000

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
    ADC_STREAM,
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

static uint16_t stream_buf[2][STREAM_FRAME_SAMPLES];
static int stream_dma_chan = -1;
static volatile int stream_write_idx = 0;
static volatile int stream_ready_idx = -1;
static volatile uint32_t stream_overruns = 0;
static volatile bool stream_running = false;

#define PLATFORM_WATCHDOG_MAX_MS 8388u

static bool reset_was_watchdog;
static uint32_t watchdog_restart_count;
static bool watchdog_is_enabled;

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

static void stream_dma_irq_handler(void)
{
    if (!stream_running) {
        return;
    }

    dma_channel_acknowledge_irq1(stream_dma_chan);

    int done = stream_write_idx;

    if (stream_ready_idx >= 0) {
        stream_overruns++;
    }

    stream_ready_idx = done;

    int next = done ^ 1;
    stream_write_idx = next;

    dma_channel_set_write_addr(stream_dma_chan, stream_buf[next], false);
    dma_channel_set_trans_count(stream_dma_chan, STREAM_FRAME_SAMPLES, false);
    dma_channel_start(stream_dma_chan);
}

bool platform_blink_start(uint32_t period_ms)
{
    if (period_ms < 10 || period_ms > 60000) {
        return false;
    }

    platform_blink_stop();
    blink_toggles = 0;

    blink_running = add_repeating_timer_ms(
        -(int32_t)period_ms, on_blink, NULL, &blink_timer
    );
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
    if (adc_user != ADC_FREE ||
        count == 0 ||
        count > PLATFORM_CAPTURE_MAX ||
        period_us == 0) {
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
            capture->handler_percent =
                (float)capture_handler_us * 100.0f / (float)total_us;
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
    if (adc_user != ADC_FREE ||
        count == 0 ||
        count > PLATFORM_BLOCK_MAX) {
        return false;
    }

    if (dma_chan < 0) {
        dma_chan = dma_claim_unused_channel(true);
    }

    dma_channel_config cfg = dma_channel_get_default_config(dma_chan);
    channel_config_set_transfer_data_size(&cfg, DMA_SIZE_16);
    channel_config_set_read_increment(&cfg, false);
    channel_config_set_write_increment(&cfg, true);
    channel_config_set_dreq(&cfg, DREQ_ADC);
    channel_config_set_irq_quiet(&cfg, false);
    channel_config_set_chain_to(&cfg, dma_chan);

    dma_channel_configure(
        dma_chan,
        &cfg,
        dma_buffer,
        &adc_hw->fifo,
        count,
        false
    );

    dma_count = count;
    dma_done = false;

    adc_select_input(ADC_CHANNEL);

    while (!adc_fifo_is_empty()) {
        (void)adc_fifo_get();
    }

    adc_fifo_setup(true, true, 1, false, false);
        adc_set_clkdiv(
        48000000.0f / (float)PLATFORM_SAMPLE_RATE_HZ - 1.0f
    );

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

bool platform_dma_capture_get(
    const uint16_t **samples,
    uint32_t *count,
    uint32_t *time_us)
{
    if (!dma_done) {
        return false;
    }

    *samples = dma_buffer;
    *count = dma_count;
    *time_us = dma_end_us - dma_start_us;
    return true;
}

bool platform_stream_start(void)
{
    if (adc_user != ADC_FREE) {
        return false;
    }

    if (stream_dma_chan < 0) {
        stream_dma_chan = dma_claim_unused_channel(true);
    }

    stream_write_idx = 0;
    stream_ready_idx = -1;
    stream_overruns = 0;

    dma_channel_config cfg = dma_channel_get_default_config(stream_dma_chan);
    channel_config_set_transfer_data_size(&cfg, DMA_SIZE_16);
    channel_config_set_read_increment(&cfg, false);
    channel_config_set_write_increment(&cfg, true);
    channel_config_set_dreq(&cfg, DREQ_ADC);
    channel_config_set_irq_quiet(&cfg, false);
    channel_config_set_chain_to(&cfg, stream_dma_chan);

    dma_channel_configure(
        stream_dma_chan,
        &cfg,
        stream_buf[0],
        &adc_hw->fifo,
        STREAM_FRAME_SAMPLES,
        false
    );

    adc_select_input(ADC_CHANNEL);

    while (!adc_fifo_is_empty()) {
        (void)adc_fifo_get();
    }

    adc_fifo_setup(true, true, 1, false, false);
    adc_set_clkdiv(
       48000000.0f / (float)PLATFORM_SAMPLE_RATE_HZ - 1.0f
    );

    dma_hw->ints1 = 1u << stream_dma_chan;
    dma_channel_set_irq1_enabled(stream_dma_chan, true);

    irq_set_exclusive_handler(DMA_IRQ_1, stream_dma_irq_handler);
    irq_set_enabled(DMA_IRQ_1, true);

    stream_running = true;
    adc_user = ADC_STREAM;

    dma_channel_start(stream_dma_chan);
    adc_run(true);

    return true;
}

void platform_stream_stop(void)
{
    if (!stream_running) {
        return;
    }

    irq_set_enabled(DMA_IRQ_1, false);
    dma_channel_set_irq1_enabled(stream_dma_chan, false);

    stream_running = false;
    adc_user = ADC_FREE;

    adc_run(false);

    dma_channel_config cfg = dma_channel_get_default_config(stream_dma_chan);
    channel_config_set_chain_to(&cfg, stream_dma_chan);
    dma_channel_set_config(stream_dma_chan, &cfg, false);

    dma_channel_abort(stream_dma_chan);
    dma_hw->ints1 = 1u << stream_dma_chan;

    while (!adc_fifo_is_empty()) {
        (void)adc_fifo_get();
    }

    adc_fifo_setup(false, false, 0, false, false);
    adc_set_clkdiv(0.0f);

    stream_ready_idx = -1;
}

bool platform_stream_get_ready(const uint16_t **samples, uint32_t *count)
{
    if (stream_ready_idx < 0) {
        return false;
    }

    irq_set_enabled(DMA_IRQ_1, false);
    int idx = stream_ready_idx;
    stream_ready_idx = -1;
    irq_set_enabled(DMA_IRQ_1, true);

    *samples = stream_buf[idx];
    *count = STREAM_FRAME_SAMPLES;
    return true;
}

uint32_t platform_stream_overruns(void)
{
    return stream_overruns;
}

void platform_write(const uint8_t *data, uint32_t len)
{
    stdio_put_string((const char *)data, (int)len, false, false);
}

bool platform_tone_set(uint32_t freq_hz)
{
    if (freq_hz == 0) {
        pwm_set_gpio_level(TONE_PIN, 0);
        return true;
    }

    if (freq_hz < 20 || freq_hz > 20000) {
        return false;
    }

    uint32_t period_us = 1000000u / freq_hz;
    if (period_us < 2u) {
        period_us = 2u;
    }

    uint32_t wrap = period_us - 1u;
    uint32_t level = period_us / 2u;

    uint slice = pwm_gpio_to_slice_num(TONE_PIN);
    uint chan = pwm_gpio_to_channel(TONE_PIN);

    pwm_set_wrap(slice, wrap);
    pwm_set_chan_level(slice, chan, level);
    pwm_set_enabled(slice, true);

    return true;
}

bool platform_watchdog_enable(uint32_t timeout_ms)
{
    if (timeout_ms < 1u || timeout_ms > PLATFORM_WATCHDOG_MAX_MS) {
        return false;
    }

    watchdog_enable(timeout_ms, false);
    watchdog_is_enabled = true;
    return true;
}

void platform_watchdog_update(void)
{
    if (watchdog_is_enabled) {
        watchdog_update();
    }
}

bool platform_reset_was_watchdog(void)
{
    return reset_was_watchdog;
}

uint32_t platform_watchdog_restarts(void)
{
    return watchdog_restart_count;
}

void platform_init(void)
{
    // The watchdog scratch registers survive a watchdog reset, but are cleared
    // by a power-on reset. Scratch register 4 is reserved by the Pico SDK.
    reset_was_watchdog = watchdog_caused_reboot();

    if (reset_was_watchdog) {
        watchdog_restart_count = watchdog_hw->scratch[0];
        if (watchdog_restart_count != UINT32_MAX) {
            watchdog_restart_count++;
        }
    } else {
        watchdog_restart_count = 0;
    }

    watchdog_hw->scratch[0] = watchdog_restart_count;
    watchdog_is_enabled = false;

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

    gpio_set_function(TONE_PIN, GPIO_FUNC_PWM);

    uint tone_slice = pwm_gpio_to_slice_num(TONE_PIN);
    pwm_config tone_cfg = pwm_get_default_config();

    pwm_config_set_clkdiv(
        &tone_cfg,
        (float)clock_get_hz(clk_sys) / (float)TONE_COUNT_HZ
    );
    pwm_config_set_wrap(&tone_cfg, 65535);

    pwm_init(tone_slice, &tone_cfg, true);
    pwm_set_gpio_level(TONE_PIN, 0);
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