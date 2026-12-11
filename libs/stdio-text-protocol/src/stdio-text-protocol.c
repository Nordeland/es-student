#include <stdio-text-protocol/stdio-text-protocol.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "pico/stdlib.h"

static char buffer[STDIO_TEXT_PROTOCOL_MAX_LINE + 1];
static int length = 0;
static command_t cmd;

void stdio_text_protocol_init(void)
{
    length = 0;
    cmd.truncated = false;
}

const command_t *stdio_text_protocol_handle(void)
{
    int c = getchar_timeout_us(0);
    if (c == PICO_ERROR_TIMEOUT) return NULL;

    if (c == 0x08 || c == 0x7F)
    {
        if (length > 0)
        {
            length--;
            printf("\b \b");
            if (length == 0) {
                cmd.truncated = false;
            }
        }
        return NULL;
    }

    if (c == '\r' || c == '\n')
    {
        putchar('\n');
        buffer[length] = '\0';
        
        int current_len = length;
        length = 0;
        
        if (current_len == 0) return NULL;

        cmd.name = NULL;
        cmd.argc = 0;

        int i = 0;
        bool in_word = false;

        while (buffer[i] != '\0')
        {
            if (buffer[i] == ' ')
            {
                in_word = false;
                buffer[i] = '\0';
            }
            else
            {
                if (!in_word)
                {
                    in_word = true;
                    if (cmd.name == NULL)
                    {
                        cmd.name = &buffer[i];
                    }
                    else
                    {
                        if (cmd.argc < STDIO_TEXT_PROTOCOL_MAX_ARGS)
                        {
                            cmd.argv[cmd.argc] = &buffer[i];
                        }
                        else
                        {
                            cmd.truncated = true;
                        }
                        cmd.argc++;
                    }
                }
            }
            i++;
        }

        if (cmd.name == NULL) return NULL;
        return &cmd;
    }

    if (length == 0) {
        cmd.truncated = false; 
    }

    if (length < STDIO_TEXT_PROTOCOL_MAX_LINE)
    {
        buffer[length++] = (char)c;
        putchar(c);
    }
    else
    {
        cmd.truncated = true;
    }
    return NULL;
}