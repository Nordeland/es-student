#include "api-commands.h"
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <device/device.h>
#include <profiling/profiling.h>
#include <systime/systime.h>
#include <led-task/led-task.h>
#include <button-task/button-task.h>
#include <pi-task/pi-task.h>
#include <telemetry-task/telemetry-task.h>
#include <block-task/block-task.h>
#include <stream-task/stream-task.h>
#include "firmware.h"
#include "platform/platform.h"

#define STREAM_BLINK_PERIOD_MS 250

#define MIC_DEFAULT_WINDOW_MS 100
#define MIC_BIAS_SAMPLES 4410
#define MIC_MAX_WINDOW_MS ((uint64_t)PLATFORM_BLOCK_MAX * 1000ULL / PLATFORM_SAMPLE_RATE_HZ)

static bool parse_u64(const char *text, uint64_t *value);
static bool start_block(uint32_t count, block_callback_t callback);
static void print_mic_level(const uint16_t *samples, uint32_t count, uint32_t time_us);



static void cmd_mic_level(const command_t *command)
{
    uint64_t window_ms = MIC_DEFAULT_WINDOW_MS;

    if (command->argc > 1) {
        printf("error: usage mic_level [<ms>]\n");
        return;
    }

    if (command->argc == 1) {
        if (!parse_u64(command->argv[0], &window_ms)) {
            printf("error: usage mic_level [<ms>]\n");
            return;
        }
    }

    if (window_ms == 0 || window_ms > MIC_MAX_WINDOW_MS) {
        printf("error: ms must be 1..185\n");
        return;
    }

    uint64_t count64 = window_ms * PLATFORM_SAMPLE_RATE_HZ / 1000ULL;

    if (!start_block((uint32_t)count64, print_mic_level)) {
        printf("error: adc busy\n");
    }
}

static bool parse_u32(const char *text, uint32_t *value)
{
    if (!isdigit((unsigned char)text[0])) return false;

    char *end;
    errno = 0;
    unsigned long number = strtoul(text, &end, 10);

    if (*end != '\0' || errno == ERANGE || number > UINT32_MAX) {
        return false;
    }

    *value = (uint32_t)number;
    return true;
}

static bool parse_u64(const char *text, uint64_t *value)
{
    if (!isdigit((unsigned char)text[0])) return false;

    char *end;
    errno = 0;
    unsigned long long number = strtoull(text, &end, 10);

    if (*end != '\0') return false;

    *value = (uint64_t)number;
    return true;
}

static void print_mic_bias(
    const uint16_t *samples,
    uint32_t count,
    uint32_t time_us)
{
    (void)time_us;
    uint64_t sum = 0;

    for (uint32_t i = 0; i < count; i++) {
        sum += samples[i];
    }

    float mean_code = (float)sum / (float)count;
    printf("mic: bias %.3f V\n", platform_adc_volts((uint16_t)mean_code));
}

static void print_mic_level(
    const uint16_t *samples,
    uint32_t count,
    uint32_t time_us)
{
    (void)time_us;

    uint64_t sum = 0;
    for (uint32_t i = 0; i < count; i++) {
        sum += samples[i];
    }
    float mean_code = (float)sum / (float)count;

    const float code_to_mv = 3.3f * 1000.0f / 4096.0f;

    float sum_sq = 0.0f;
    float peak_mv = 0.0f;

    for (uint32_t i = 0; i < count; i++) {
        float delta_mv = ((float)samples[i] - mean_code) * code_to_mv;
        sum_sq += delta_mv * delta_mv;
        float abs_mv = delta_mv < 0.0f ? -delta_mv : delta_mv;
        if (abs_mv > peak_mv) peak_mv = abs_mv;
    }

    float rms_mv = sqrtf(sum_sq / (float)count);
    uint32_t window_ms = (uint32_t)((uint64_t)count * 1000ULL / PLATFORM_SAMPLE_RATE_HZ);

    printf("mic: level %.1f mV rms, peak %.1f mV, %u ms\n",
           rms_mv, peak_mv, (unsigned)window_ms);
}

static void cmd_mic_bias(const command_t *command)
{
    (void)command;

    if (!start_block(MIC_BIAS_SAMPLES, print_mic_bias)) {
        printf("error: adc busy\n");
    }
}

static void print_led_state(void)
{
    led_state_t state = led_task_get_state();
    const char *state_str = "off";

    if (state == LED_STATE_ON) state_str = "on";
    else if (state == LED_STATE_BLINK) state_str = "blink";

    printf("led: %s, period %u ms\n",
           state_str,
           (unsigned)led_task_get_period_ms());
}

static void cmd_timer_blink_start(const command_t *command)
{
    uint32_t period_ms;

    if (command->argc != 1 ||
        !parse_u32(command->argv[0], &period_ms)) {
        printf("error: usage timer_blink_start <period_ms>\n");
        return;
    }

    if (!platform_blink_start(period_ms)) {
        printf("error: period_ms must be 10..60000\n");
        return;
    }

    led_task_set_state(LED_STATE_OFF);
    printf("timer_blink: started, period %u ms\n",
           (unsigned)period_ms);
}

static void cmd_timer_blink_stop(const command_t *command)
{
    (void)command;
    uint32_t toggles = platform_blink_stop();
    printf("timer_blink: stopped, %u toggles\n", (unsigned)toggles);
}

static void cmd_cap_start(const command_t *command)
{
    uint32_t count;
    uint32_t period_us;

    if (command->argc != 2 ||
        !parse_u32(command->argv[0], &count) ||
        !parse_u32(command->argv[1], &period_us)) {
        printf("error: usage cap_start <N> <period_us>\n");
        return;
    }

    if (count == 0 ||
        count > PLATFORM_CAPTURE_MAX ||
        period_us < 10) {
        printf("error: N must be 1..2000, period_us at least 10\n");
        return;
    }

    if (telemetry_task_is_running() || platform_adc_busy()) {
        printf("error: adc busy\n");
        return;
    }

    if (!platform_capture_start(count, period_us)) {
        printf("error: adc busy\n");
        return;
    }

    printf("capture: started, %u samples, period %u us\n",
           (unsigned)count,
           (unsigned)period_us);
}

static void cmd_cap_dump(const command_t *command)
{
    (void)command;

    if (!platform_capture_done()) {
        printf("error: no capture\n");
        return;
    }

    platform_capture_t cap;
    platform_capture_get(&cap);

    printf("capture: %u samples, period %u us, interval %u..%u us, handler %.1f %%\n",
           (unsigned)cap.count,
           (unsigned)cap.period_us,
           (unsigned)cap.min_interval_us,
           (unsigned)cap.max_interval_us,
           cap.handler_percent);

    for (uint32_t i = 0; i < cap.count; i++) {
        if (i % 16 == 0) {
            printf("cap:");
        }
        printf(" %u", (unsigned)cap.samples[i]);
        if ((i + 1) % 16 == 0 || i + 1 == cap.count) {
            printf("\n");
        }
    }
}

static void print_dma_cap(
    const uint16_t *samples,
    uint32_t count,
    uint32_t time_us)
{
    uint16_t min_val = samples[0];
    uint16_t max_val = samples[0];
    uint64_t sum = 0;

    for (uint32_t i = 0; i < count; i++) {
        if (samples[i] < min_val) min_val = samples[i];
        if (samples[i] > max_val) max_val = samples[i];
        sum += samples[i];
    }

    uint64_t expected_us =
        (uint64_t)count * 1000000ULL / PLATFORM_SAMPLE_RATE_HZ;
    float mean = (float)sum / (float)count;

    printf("dma_cap: %u samples in %u us, expected %llu us, "
           "min %u max %u mean %.1f\n",
           (unsigned)count,
           (unsigned)time_us,
           (unsigned long long)expected_us,
           (unsigned)min_val,
           (unsigned)max_val,
           mean);
}

static bool start_block(uint32_t count, block_callback_t callback)
{
    if (telemetry_task_is_running() || platform_adc_busy()) {
        return false;
    }
    return block_task_start(count, callback);
}

static void cmd_dma_cap(const command_t *command)
{
    uint32_t count;

    if (command->argc != 1 ||
        !parse_u32(command->argv[0], &count)) {
        printf("error: usage dma_cap <N>\n");
        return;
    }

    if (count == 0 || count > PLATFORM_BLOCK_MAX) {
        printf("error: N must be 1..8192\n");
        return;
    }

    if (!start_block(count, print_dma_cap)) {
        printf("error: adc busy\n");
        return;
    }
}

void api_send_frame(
    const uint16_t *samples,
    uint32_t count,
    uint32_t frame_no,
    uint32_t bits)
{
    static uint8_t frame[6 + STREAM_FRAME_SAMPLES * 2];

    frame[0] = (uint8_t)(STREAM_SYNC_WORD & 0xFF);
    frame[1] = (uint8_t)((STREAM_SYNC_WORD >> 8) & 0xFF);
    frame[2] = (uint8_t)(frame_no & 0xFF);
    frame[3] = (uint8_t)((frame_no >> 8) & 0xFF);
    frame[4] = (uint8_t)(count & 0xFF);
    frame[5] = (uint8_t)((count >> 8) & 0xFF);

    uint32_t pos = 6;

    if (bits == 16) {
        for (uint32_t i = 0; i < count; i++) {
            frame[pos++] = (uint8_t)(samples[i] & 0xFF);
            frame[pos++] = (uint8_t)((samples[i] >> 8) & 0xFF);
        }
    } else {
        for (uint32_t i = 0; i < count; i++) {
            frame[pos++] = (uint8_t)(samples[i] >> 4);
        }
    }

    platform_write(frame, pos);
}

static void cmd_stream_start(const command_t *command)
{
    uint32_t bits = 16;

    if (command->argc > 1) {
        printf("error: usage stream_start [8|16]\n");
        return;
    }

    if (command->argc == 1) {
        if (!parse_u32(command->argv[0], &bits) ||
            (bits != 8 && bits != 16)) {
            printf("error: usage stream_start [8|16]\n");
            return;
        }
    }

    if (telemetry_task_is_running() ||
        platform_adc_busy() ||
        stream_task_is_running()) {
        printf("error: adc busy\n");
        return;
    }

    led_task_set_state(LED_STATE_OFF);
    platform_blink_start(STREAM_BLINK_PERIOD_MS);

    printf("stream: started, %u Hz, %u bit\n",
           (unsigned)PLATFORM_SAMPLE_RATE_HZ,
           (unsigned)bits);

    if (!stream_task_start(bits)) {
        printf("error: adc busy\n");
        return;
    }
}

static void cmd_stream_stop(const command_t *command)
{
    (void)command;

    if (stream_task_is_running()) {
        stream_task_stop();
        platform_blink_stop();
    }

    printf("stream: stopped, %u frames, %u samples, %u overruns\n",
           (unsigned)stream_task_frames(),
           (unsigned)stream_task_samples(),
           (unsigned)stream_task_overruns());
}

void api_print_telemetry(uint64_t time_us, float voltage, float temp)
{
    printf("tm: %llu %.3f %.1f\n",
           (unsigned long long)time_us,
           voltage,
           temp);
}

static void cmd_tm_start(const command_t *command)
{
    if (platform_adc_busy()) {
        printf("error: adc busy\n");
        return;
    }

    uint32_t period_ms = 100;

    if (command->argc > 1) {
        printf("error: usage tm_start [<period_ms>]\n");
        return;
    }

    if (command->argc == 1) {
        if (!parse_u32(command->argv[0], &period_ms)) {
            printf("error: usage tm_start [<period_ms>]\n");
            return;
        }
    }

    if (telemetry_task_start(period_ms)) {
        printf("telemetry: started, period %u ms\n",
               (unsigned)period_ms);
    } else {
        printf("error: period_ms must be at least 10\n");
    }
}

static void cmd_tm_stop(const command_t *command)
{
    (void)command;
    telemetry_task_stop();
    printf("telemetry: stopped\n");
}

static void cmd_charge_on(const command_t *command)
{
    (void)command;
    platform_rc_charge_set(true);
    printf("charge: on\n");
}

static void cmd_charge_off(const command_t *command)
{
    (void)command;
    platform_rc_charge_set(false);
    printf("charge: off\n");
}

static void cmd_get_voltage(const command_t *command)
{
    (void)command;

    if (platform_adc_busy()) {
        printf("error: adc busy\n");
        return;
    }

    printf("voltage: %.3f V\n", platform_voltage_read());
}

static void cmd_get_temp(const command_t *command)
{
    (void)command;

    if (platform_adc_busy()) {
        printf("error: adc busy\n");
        return;
    }

    printf("temp: %.1f C\n", platform_temp_read());
}

static void cmd_generate_tone(const command_t *command)
{
    uint32_t freq_hz;

    if (command->argc != 1 ||
        !parse_u32(command->argv[0], &freq_hz)) {
        printf("error: usage generate_tone <Hz>\n");
        return;
    }

    if (!platform_tone_set(freq_hz)) {
        printf("error: Hz must be 0 or 20..20000\n");
        return;
    }

    if (freq_hz == 0) {
        printf("tone: off\n");
    } else {
        printf("tone: %u Hz\n", (unsigned)freq_hz);
    }
}

static void cmd_info(const command_t *command)
{
    (void)command;

    device_info_t info;
    device_get_info(&info);

    printf("name: %s\n", FIRMWARE_NAME);
    printf("version: %s\n", FIRMWARE_VERSION);
    printf("project: %s\n", FIRMWARE_PROJECT);
    printf("repo: %s\n", FIRMWARE_REPO);
    printf("board: %s\n", info.board);
    printf("serial: %s\n", info.serial);
    printf("chip: manufacturer 0x%03x, part 0x%04x, revision %u\n",
           (unsigned)info.manufacturer,
           (unsigned)info.part,
           (unsigned)info.revision);
    printf("pico-sdk: %s\n", info.sdk_version);
}

static void cmd_uptime(const command_t *command)
{
    (void)command;
    printf("uptime: %llu ms\n",
           (unsigned long long)systime_ms());
}

static void cmd_profiling(const command_t *command)
{
    (void)command;

#if PROFILING_ENABLED
    profiling_result_t res;

    for (uint32_t i = 0; i < STOPWATCH_COUNT; i++) {
        if (profiling_get(i, &res)) {
            printf("%-10s count %-8u mean %.2f us  max %u us\n",
                   res.name,
                   (unsigned)res.count,
                   res.mean_us,
                   (unsigned)res.max_us);
        }
    }
#else
    printf("profiling is disabled in this build\n");
#endif
}

static void cmd_profiling_reset(const command_t *command)
{
    (void)command;
    profiling_reset();
    printf("profiling reset\n");
}

static void cmd_led_enable(const command_t *command)
{
    (void)command;
    led_task_set_state(LED_STATE_ON);
    print_led_state();
}

static void cmd_led_disable(const command_t *command)
{
    (void)command;
    led_task_set_state(LED_STATE_OFF);
    print_led_state();
}

static void cmd_led_blink(const command_t *command)
{
    (void)command;
    led_task_set_state(LED_STATE_BLINK);
    print_led_state();
}

static void cmd_led_period(const command_t *command)
{
    uint32_t period_ms;

    if (command->argc != 1 ||
        !parse_u32(command->argv[0], &period_ms)) {
        printf("error: usage led_period <period_ms>\n");
        return;
    }

    if (!led_task_set_period_ms(period_ms)) {
        printf("error: period_ms must be greater than 0\n");
        return;
    }

    print_led_state();
}

static void cmd_button(const command_t *command)
{
    (void)command;

    const char *state_str =
        button_task_is_pressed() ? "pressed" : "released";

    printf("button: %s, presses %u\n",
           state_str,
           (unsigned)button_task_get_press_count());
}

static void cmd_pi_start(const command_t *command)
{
    uint32_t terms = 1000000;

    if (command->argc > 1) {
        printf("error: usage pi_start [terms]\n");
        return;
    }

    if (command->argc == 1) {
        if (!parse_u32(command->argv[0], &terms)) {
            printf("error: usage pi_start [terms]\n");
            return;
        }
    }

    if (terms == 0) {
        printf("error: terms must be greater than 0\n");
        return;
    }

    if (pi_task_start(terms)) {
        printf("pi: started, %u terms\n", (unsigned)terms);
    } else {
        printf("error: pi is busy\n");
    }
}

static void cmd_pi(const command_t *command)
{
    (void)command;

    pi_state_t state = pi_task_get_state();

    if (state == PI_STATE_NOT_STARTED) {
        printf("pi: not started\n");
    } else if (state == PI_STATE_CALCULATING) {
        printf("pi: running\n");
    } else {
        double val;
        uint64_t time_ms;

        pi_task_get_result(&val, &time_ms);

        printf("pi: %.9f in %llu ms\n",
               val,
               (unsigned long long)time_ms);
    }
}



static void cmd_reset_reason(const command_t *command)
{
    (void)command;
    printf("reset: %s, restarts %u\n",
           platform_reset_was_watchdog() ? "watchdog" : "other",
           (unsigned)platform_watchdog_restarts());
}

static void cmd_wdt_enable(const command_t *command)
{
    uint32_t timeout_ms;

    if (command->argc != 1 ||
        !parse_u32(command->argv[0], &timeout_ms)) {
        printf("error: usage wdt_enable <timeout_ms>\n");
        return;
    }

    if (!platform_watchdog_enable(timeout_ms)) {
        printf("error: timeout_ms must be 1..8388\n");
        return;
    }

    printf("wdt: enabled, timeout %u ms\n", (unsigned)timeout_ms);
}

static void cmd_hang(const command_t *command)
{
    (void)command;
    printf("hang: superloop stopped\n");
    fflush(stdout);

    while (1) {
        __asm volatile ("wfi");
    }
}

const api_command_t api_commands[] = {
    { "info", "device passport", cmd_info },
    { "uptime", "time since reset", cmd_uptime },
    { "profiling", "superloop profiling", cmd_profiling },
    { "profiling_reset", "reset profiling", cmd_profiling_reset },
    { "led_enable", "turn led on", cmd_led_enable },
    { "led_disable", "turn led off", cmd_led_disable },
    { "led_blink", "make led blink", cmd_led_blink },
    { "led_period", "set led period: led_period <ms>", cmd_led_period },
    { "button", "button state and presses", cmd_button },
    { "pi_start", "start pi calculation: pi_start [terms]", cmd_pi_start },
    { "pi", "pi calculation result", cmd_pi },
    { "get_voltage", "voltage on GP26, ADC input 0", cmd_get_voltage },
    { "get_temp", "chip temperature, degrees Celsius", cmd_get_temp },
    { "tm_start", "start telemetry: tm_start [<period_ms>]", cmd_tm_start },
    { "tm_stop", "stop telemetry", cmd_tm_stop },
    { "charge_on", "turn on RC charge", cmd_charge_on },
    { "charge_off", "turn off RC charge", cmd_charge_off },
    { "timer_blink_start", "blink led by timer: timer_blink_start <period_ms>", cmd_timer_blink_start },
    { "timer_blink_stop", "stop timer blink, number of toggles", cmd_timer_blink_stop },
    { "cap_start", "capture samples: cap_start <N> <period_us>", cmd_cap_start },
    { "cap_dump", "dump captured samples", cmd_cap_dump },
    { "dma_cap", "dma capture block: dma_cap <N>", cmd_dma_cap },
    { "generate_tone", "generate tone on GP20: generate_tone <Hz>", cmd_generate_tone },
    { "stream_start", "start audio stream: stream_start [8|16]", cmd_stream_start },
    { "stream_stop", "stop audio stream", cmd_stream_stop },
    { "reset_reason", "reason of last reset", cmd_reset_reason },
    { "wdt_enable", "enable watchdog: wdt_enable <timeout_ms>", cmd_wdt_enable },
    { "hang", "stop superloop", cmd_hang },
    { "mic_bias", "measure microphone bias", cmd_mic_bias },
    { "mic_level", "measure microphone level: mic_level [<ms>]", cmd_mic_level }
};

const uint32_t api_command_count =
    sizeof(api_commands) / sizeof(api_commands[0]);