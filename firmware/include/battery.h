// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 lyra XE1POC
#pragma once
#include <stdint.h>
#include <stdbool.h>

/* La interfaz solo lee la ultima muestra. La tarea de alimentacion decide cuando medir. */
uint16_t battery_last_mv(void);
bool battery_shutdown_due(uint32_t now_ms);
