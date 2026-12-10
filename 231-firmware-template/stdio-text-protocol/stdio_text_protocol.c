#include "stdio_text_protocol.h"
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "pico/stdlib.h"

#define MAX_LINE_LEN 63
#define MAX_ARGS 5

static char line[MAX_LINE_LEN + 1];
static int line_len = 0;
static int argc = 0;
static char *argv[MAX_ARGS];
static bool is_truncated = false;

void stdio_text_protocol_init(void) 
{
    line_len = 0;
    argc = 0;
}

int stdio_text_protocol_argc(void) { return argc; }
char **stdio_text_protocol_argv(void) { return argv; }

const command_t *stdio_text_protocol_handle(void) 
{
    int symbol = getchar_timeout_us(0);
    if (symbol == PICO_ERROR_TIMEOUT) return NULL;

    // Обработка Backspace
    if (symbol == 0x7f || symbol == 0x08) 
    {
        if (line_len > 0) 
        {
            line_len--;
            printf("\b \b");
        }
        return NULL;
    }

    if (symbol == '\r' || symbol == '\n') 
    {
        putchar('\n');
        line[line_len] = '\0';
        
        int current_len = line_len;
        line_len = 0;
        
        if (is_truncated) 
        {
            printf("error: command longer than 63 characters or 4 arguments.\n");
            is_truncated = false;
            return NULL;
        }
        
        if (current_len == 0) return NULL;

        argc = 0;
        char *ptr = line;
        while (*ptr) 
        {
            while (*ptr == ' ') ptr++;
            if (*ptr == '\0') break;
            if (argc >= MAX_ARGS) 
            {
                printf("error: command longer than 63 characters or 4 arguments.\n");
                return NULL;
            }
            argv[argc++] = ptr;
            while (*ptr && *ptr != ' ') ptr++;
            if (*ptr == ' ') { *ptr = '\0'; ptr++; }
        }
        
        if (argc == 0) return NULL;

        if (strcmp(argv[0], "help") == 0) 
        {
            printf("help             list of commands\n");
            for (int i = 0; i < api_command_count; i++) 
            {
                printf("%-16s %s\n", api_commands[i].name, api_commands[i].help);
            }
            return NULL;
        }

                for (int i = 0; i < api_command_count; i++) 
        {
            if (strcmp(argv[0], api_commands[i].name) == 0) 
            {
                return &api_commands[i];
            }
        }

        printf("error: unknown command '%s', try help.\n", argv[0]);
        return NULL;
    }

    
    if (line_len < MAX_LINE_LEN) 
    {
        line[line_len++] = (char)symbol;
        putchar(symbol);
    } 
    else 
    {
        is_truncated = true;
    }
    return NULL;
}