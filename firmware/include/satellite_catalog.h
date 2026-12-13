// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "satellite/orbit.h"

#define SATELLITE_CATALOG_LIMIT 6u

typedef struct {
    uint32_t id;
    uint32_t downlink_hz;
    char name[16];
    char line1[70];
    char line2[70];
} satellite_entry_t;

typedef struct {
    uint8_t count;
    uint8_t reserved[3];
    satellite_entry_t entries[SATELLITE_CATALOG_LIMIT];
} satellite_catalog_t;

bool satellite_entry_orbit(const satellite_entry_t *entry, satellite_orbit_t *orbit);
const satellite_catalog_t *satellite_catalog_load(void);
bool satellite_catalog_install(const uint8_t *payload);
