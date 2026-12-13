#include "stdio-text-protocol/stdio-text-protocol.h"
#include "pico/stdlib.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static char line[STDIO_TEXT_PROTOCOL_LINE_SIZE];
static uint32_t length;
static bool discarding;
static command_t command;

void stdio_text_protocol_init(void)
{
    length = 0;
    discarding = false;
}

static const command_t *parse_line(bool keep_tail)
{
    command.name = NULL;
    command.argc = 0;
    command.tail = NULL;
    command.truncated = discarding;

    if (discarding)
    {
        return &command;
    }

    char *p = line;
    while (*p != '\0' && isspace((unsigned char)*p))
    {
        p++;
    }

    if (*p == '\0')
    {
        return NULL;
    }

    command.name = p;
    while (*p != '\0' && !isspace((unsigned char)*p))
    {
        p++;
    }

    if (*p != '\0')
    {
        *p++ = '\0';
    }

    while (*p != '\0')
    {
        while (*p != '\0' && isspace((unsigned char)*p))
        {
            p++;
        }
        if (*p == '\0')
        {
            break;
        }

        if (command.argc >= STDIO_TEXT_PROTOCOL_MAX_ARGS)
        {
            if (keep_tail)
            {
                command.tail = p;
                break;
            }
            command.truncated = true;
            return &command;
        }

        command.argv[command.argc++] = p;
        while (*p != '\0' && !isspace((unsigned char)*p))
        {
            p++;
        }
        if (*p != '\0')
        {
            *p++ = '\0';
        }
    }

    return &command;
}

static const command_t *poll_protocol(bool keep_tail)
{
    int ch = getchar_timeout_us(0);
    while (ch != PICO_ERROR_TIMEOUT)
    {
        if (ch == '\r' || ch == '\n')
        {
            line[length] = '\0';
            const command_t *result = parse_line(keep_tail);
            length = 0;
            discarding = false;
            if (result != NULL)
            {
                return result;
            }
        }
        else if (!discarding)
        {
            if (length + 1 < STDIO_TEXT_PROTOCOL_LINE_SIZE)
            {
                line[length++] = (char)ch;
            }
            else
            {
                discarding = true;
            }
        }

        ch = getchar_timeout_us(0);
    }

    return NULL;
}

const command_t *stdio_text_protocol_handle(void)
{
    return poll_protocol(false);
}

const command_t *stdio_text_protocol_handle_with_tail(void)
{
    return poll_protocol(true);
}
