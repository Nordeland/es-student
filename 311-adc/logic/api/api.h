#pragma once
#include <stdio-text-protocol/stdio-text-protocol.h>
#include <stdint.h> 

void api_handle(const command_t *command);
void api_print_telemetry(uint64_t time_us, float voltage, float temp);