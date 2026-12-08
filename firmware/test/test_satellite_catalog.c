// SPDX-License-Identifier: Apache-2.0
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "layout.h"
#include "satellite_catalog.h"
#include "spiflash.h"

static uint8_t flash[8192];
static bool interrupt_write;

int radio_band_of(uint32_t frequency)
{
    return frequency >= 40000000u && frequency < 48000000u ? 0 : -1;
}

void spiflash_read(uint32_t address, void *data, uint32_t size)
{
    memcpy(data, flash + (address - FLASH_SATELLITE_CATALOG), size);
}

void spiflash_erase_sector(uint32_t address)
{
    memset(flash + (address - FLASH_SATELLITE_CATALOG), 0xff, 4096);
}

void spiflash_program(uint32_t address, const void *data, uint32_t size)
{
    uint8_t *target = flash + (address - FLASH_SATELLITE_CATALOG);
    const uint8_t *bytes = data;
    if (interrupt_write && size > 4u) size /= 2u;
    for (uint32_t i = 0; i < size; i++) target[i] &= bytes[i];
}

int main(void)
{
    static satellite_catalog_t catalog = {
        .count = 1,
        .entries = {{.id = 5, .downlink_hz = 437800000, .name = "VANGUARD TEST",
            .line1 = "1 00005U 58002B   00179.78495062  .00000023  00000-0  28098-4 0  4753",
            .line2 = "2 00005  34.2682 348.7242 1859667 331.7664  19.3264 10.82419157413667"}},
    };
    memset(flash, 0xff, sizeof(flash));
    assert(satellite_catalog_load()->count == 0);
    assert(satellite_catalog_install((const uint8_t *)&catalog));
    assert(satellite_catalog_load()->entries[0].downlink_hz == 437800000u);
    satellite_orbit_t orbit;
    satellite_observation_t observation;
    assert(satellite_entry_orbit(&satellite_catalog_load()->entries[0], &orbit));
    assert(satellite_orbit_observe(&orbit, orbit.epoch_s + 1, 194000000, -988800000, 2200, &observation));
    assert(observation.azimuth_tenths_deg < 3600u);

    catalog.entries[0].downlink_hz = 436800000u;
    interrupt_write = true;
    assert(!satellite_catalog_install((const uint8_t *)&catalog));
    assert(satellite_catalog_load()->entries[0].downlink_hz == 437800000u);
    interrupt_write = false;
    assert(satellite_catalog_install((const uint8_t *)&catalog));
    assert(satellite_catalog_load()->entries[0].downlink_hz == 436800000u);
    catalog.entries[0].line2[68] = '0';
    assert(!satellite_catalog_install((const uint8_t *)&catalog));
    assert(satellite_catalog_load()->entries[0].downlink_hz == 436800000u);
    puts("Satellite catalog, observation and interrupted update: OK");
}
