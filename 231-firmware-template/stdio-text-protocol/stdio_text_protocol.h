#pragma once
#include "api.h"

void stdio_text_protocol_init(void);
const command_t *stdio_text_protocol_handle(void);
int stdio_text_protocol_argc(void);
char **stdio_text_protocol_argv(void);