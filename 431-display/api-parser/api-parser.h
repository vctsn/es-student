#pragma once
#include <stdbool.h>
#include "stdio-text-protocol/stdio-text-protocol.h"
#include "mif/display-mif.h"
bool api_parse_backlight(const command_t *command, bool *enabled);
bool api_parse_screen(const command_t *command, display_mif_color_t *rgb);
