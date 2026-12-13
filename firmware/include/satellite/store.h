// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 lyra XE1POC (RT-1000 Pro port)
#pragma once
#include <stdint.h>

#define SATELLITE_TLE_LINE_LENGTH 69u

/* Orbital record used by the RadioFoundry propagation code. */
typedef struct {
    uint32_t catalog_id;
    uint32_t epoch;
    char line1[SATELLITE_TLE_LINE_LENGTH + 1u];
    char line2[SATELLITE_TLE_LINE_LENGTH + 1u];
} satellite_record_t;
