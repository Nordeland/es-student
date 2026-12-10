#include "api.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "device.h"
#include "profiling.h"
#include "pico/stdlib.h"

const uint CALC_PI_TERMS = 1000000;
volatile double pi_result;

double calc_pi(uint terms)
{
    double sum = 0.0;
    double sign = 1.0;
    for (uint k = 0; k < terms; k++)
    {
        sum += sign / (2.0 * k + 1.0);
        sign = -sign;
    }
    return sum * 4.0;
}

static bool parse_u32(const char *text, uint32_t *result)
{
    char *end;
    unsigned long val = strtoul(text, &end, 10);
    if (end == text || *end != '\0' || val > 0xFFFFFFFF) return false;
    *result = (uint32_t)val;
    return true;
}

static void cmd_info(int argc, char *argv[]) { device_info(); }

static void cmd_uptime(int argc, char *argv[]) 
{ 
    printf("uptime: %llu ms\n", time_us_64() / 1000); 
}

static void cmd_main_time_exec(int argc, char *argv[]) 
{
    printf("iteration avg %.2f us, max %u us\n", profiling_avg_us(), (unsigned)profiling_max_us());
}

static void cmd_main_time_reset(int argc, char *argv[]) 
{
    profiling_reset_max();
    printf("max reset\n");
}

static void cmd_calc_pi(int argc, char *argv[]) 
{
    uint32_t terms = CALC_PI_TERMS;
    if (argc > 2) 
    {
        printf("error: usage calc_pi [terms]\n");
        return;
    }
    if (argc == 2) 
    {
        if (!parse_u32(argv[1], &terms)) 
        {
            printf("error: usage calc_pi [terms]\n");
            return;
        }
    }
    if (terms == 0) 
    {
        printf("error: terms must be greater than zero\n");
        return;
    }

    uint64_t start_us = time_us_64();
    pi_result = calc_pi(terms);
    uint64_t spent_us = time_us_64() - start_us;

    printf("pi: %.9f\n", pi_result);
    printf("time: %llu ms\n", spent_us / 1000);
}

const command_t api_commands[] = {
    { "info", "device passport", cmd_info },
    { "uptime", "time since reset", cmd_uptime },
    { "calc_pi", "calculate pi: calc_pi [terms]", cmd_calc_pi },
    { "main_time_exec", "superloop iteration: average and maximum", cmd_main_time_exec },
    { "main_time_reset", "reset maximum iteration", cmd_main_time_reset }
};

const int api_command_count = sizeof(api_commands) / sizeof(api_commands[0]);

extern int stdio_text_protocol_argc(void);
extern char **stdio_text_protocol_argv(void);

void api_handle(const command_t *cmd) 
{
    cmd->handler(stdio_text_protocol_argc(), stdio_text_protocol_argv());
}