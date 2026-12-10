#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    const char *name;
    const char *help;
    void (*handler)(int argc, char *argv[]);
} command_t;

extern const command_t api_commands[];
extern const int api_command_count;

void api_handle(const command_t *cmd);