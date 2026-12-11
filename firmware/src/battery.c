// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 lyra XE1POC
#include "battery.h"
#include "adc.h"

#define BATTERY_POLL_MS     60000u
#define BATTERY_CONFIRM_MS   5000u
#define LOW_MV               5900u

static uint16_t last_mv;

uint16_t battery_last_mv(void)
{
    return last_mv;
}

bool battery_shutdown_due(uint32_t now_ms)
{
    static uint32_t last_ms;
    static uint8_t low_count;
    static bool sampled;

    /* Tras una lectura baja o invalida, confirmar con muestras nuevas cada 5 s. */
    uint32_t period = last_mv < LOW_MV ? BATTERY_CONFIRM_MS : BATTERY_POLL_MS;
    if (sampled && now_ms - last_ms < period)
        return false;

    sampled = true;
    last_ms = now_ms;
    last_mv = battery_mv();
    if (last_mv <= 1000 || last_mv >= LOW_MV) {
        low_count = 0;
        return false;
    }
    return ++low_count >= 6;
}
