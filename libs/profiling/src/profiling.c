#include <profiling/profiling.h>
#include "pico/stdlib.h"

typedef struct {
    const char *name;
    uint32_t start_us;
    uint32_t count;
    uint32_t total_us;
    uint32_t max_us;
} stopwatch_t;

static stopwatch_t stopwatches[STOPWATCH_COUNT];

void profiling_stopwatch_init(uint32_t id, const char *name)
{
    if (id >= STOPWATCH_COUNT) return;
    stopwatches[id].name = name;
    stopwatches[id].count = 0;
    stopwatches[id].total_us = 0;
    stopwatches[id].max_us = 0;
}

#if PROFILING_ENABLED
void profiling_start(uint32_t id)
{
    if (id >= STOPWATCH_COUNT) return;
    stopwatches[id].start_us = time_us_32();
}

void profiling_stop(uint32_t id)
{
    if (id >= STOPWATCH_COUNT) return;
    uint32_t elapsed = time_us_32() - stopwatches[id].start_us;
    stopwatches[id].count++;
    stopwatches[id].total_us += elapsed;
    if (elapsed > stopwatches[id].max_us) {
        stopwatches[id].max_us = elapsed;
    }
}
#endif

bool profiling_get(uint32_t id, profiling_result_t *result)
{
    if (id >= STOPWATCH_COUNT || stopwatches[id].name == NULL) return false;

    result->name = stopwatches[id].name;
    result->count = stopwatches[id].count;
    result->max_us = stopwatches[id].max_us;

    if (stopwatches[id].count > 0) {
        result->mean_us = (float)stopwatches[id].total_us / stopwatches[id].count;
    } else {
        result->mean_us = 0.0f;
    }

    return true;
}

void profiling_reset(void)
{
    for (int i = 0; i < STOPWATCH_COUNT; i++) {
        stopwatches[i].count = 0;
        stopwatches[i].total_us = 0;
        stopwatches[i].max_us = 0;
    }
}