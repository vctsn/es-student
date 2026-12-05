#include "logic/edge-task/edge-task.h"

#include <stddef.h>

#include "platform/platform.h"
#include "systime/systime.h"

#define EMPTY_V     0.05f
#define RISE_V      2.0f
#define FULL_V      3.2f
#define FALL_V      1.3f
#define TIMEOUT_US  2000000ULL

typedef enum {
    EDGE_STATE_IDLE,
    EDGE_STATE_DISCHARGE,
    EDGE_STATE_RISE,
    EDGE_STATE_CHARGE,
    EDGE_STATE_FALL,
} edge_state_t;

static edge_state_t state = EDGE_STATE_IDLE;
static platform_line_mode_t current_mode = PLATFORM_LINE_PUSH_PULL;
static edge_task_callback_t done_callback = NULL;
static uint64_t phase_start_us = 0;
static uint32_t rise_time_us = 0;

static void enter(edge_state_t next_state, bool high)
{
    platform_line_set(current_mode, high);
    phase_start_us = systime_us();
    state = next_state;
}

static void finish(bool ok, uint32_t fall_us)
{
    edge_task_callback_t cb = done_callback;
    state = EDGE_STATE_IDLE;
    done_callback = NULL;

    if (cb != NULL)
    {
        cb(current_mode, ok, rise_time_us, fall_us);
    }
}

bool edge_task_start(platform_line_mode_t mode, edge_task_callback_t on_done)
{
    if (state != EDGE_STATE_IDLE)
    {
        return false;
    }

    current_mode = mode;
    done_callback = on_done;
    rise_time_us = 0;

    enter(EDGE_STATE_DISCHARGE, false);
    return true;
}

void edge_task_handle(void)
{
    if (state == EDGE_STATE_IDLE)
    {
        return;
    }

    uint64_t elapsed_us = systime_us() - phase_start_us;
    if (elapsed_us > TIMEOUT_US)
    {
        finish(false, 0);
        return;
    }

    float voltage = platform_voltage_read();

    switch (state)
    {
        case EDGE_STATE_DISCHARGE:
            if (voltage < EMPTY_V)
            {
                enter(EDGE_STATE_RISE, true);
            }
            break;

        case EDGE_STATE_RISE:
            if (voltage > RISE_V)
            {
                rise_time_us = (uint32_t)elapsed_us;
                phase_start_us = systime_us();
                state = EDGE_STATE_CHARGE;
            }
            break;

        case EDGE_STATE_CHARGE:
            if (voltage > FULL_V)
            {
                enter(EDGE_STATE_FALL, false);
            }
            break;

        case EDGE_STATE_FALL:
            if (voltage < FALL_V)
            {
                finish(true, (uint32_t)elapsed_us);
            }
            break;

        case EDGE_STATE_IDLE:
            break;
    }
}


