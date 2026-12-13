// SPDX-License-Identifier: Apache-2.0
#include <stddef.h>
#include <string.h>
#include "layout.h"
#include "radio.h"
#include "satellite_catalog.h"
#include "spiflash.h"

#define CATALOG_MAGIC UINT32_C(0x31544153) /* SAT1 */

typedef struct {
    uint32_t magic;
    uint32_t checksum;
    uint32_t generation;
    satellite_catalog_t catalog;
} catalog_bank_t;

_Static_assert(sizeof(satellite_catalog_t) == 988u, "CPS catalog payload layout");
_Static_assert(sizeof(catalog_bank_t) <= 4096u, "Catalog must fit in one sector");

static catalog_bank_t current;
static catalog_bank_t scratch;
static uint32_t active_address;

bool satellite_entry_orbit(const satellite_entry_t *entry, satellite_orbit_t *orbit)
{
    satellite_record_t record = { .catalog_id = entry->id };
    int64_t epoch;
    uint16_t fraction;
    if (!satellite_tle_epoch(entry->line1, &epoch, &fraction) || epoch < 0 || epoch > UINT32_MAX)
        return false;
    record.epoch = (uint32_t)epoch;
    memcpy(record.line1, entry->line1, sizeof(record.line1));
    memcpy(record.line2, entry->line2, sizeof(record.line2));
    return satellite_orbit_init(orbit, &record);
}

static bool catalog_valid(const satellite_catalog_t *catalog)
{
    if (catalog->count > SATELLITE_CATALOG_LIMIT || catalog->reserved[0] ||
        catalog->reserved[1] || catalog->reserved[2])
        return false;
    for (uint8_t i = 0; i < catalog->count; i++) {
        const satellite_entry_t *entry = &catalog->entries[i];
        satellite_orbit_t orbit;
        size_t name_len = 0;
        while (name_len < sizeof(entry->name) && entry->name[name_len]) {
            if (entry->name[name_len] < ' ' || entry->name[name_len] > '~')
                return false;
            name_len++;
        }
        if (!name_len || name_len == sizeof(entry->name) || !entry->downlink_hz ||
            radio_band_of(entry->downlink_hz / 10u) < 0 || !satellite_entry_orbit(entry, &orbit))
            return false;
        for (uint8_t j = 0; j < i; j++)
            if (catalog->entries[j].id == entry->id)
                return false;
    }
    return true;
}

static uint32_t checksum(const catalog_bank_t *bank)
{
    const size_t offset = offsetof(catalog_bank_t, generation);
    const uint8_t *bytes = (const uint8_t *)bank + offset;
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < sizeof(*bank) - offset; i++) {
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ ((crc & 1u) ? UINT32_C(0xEDB88320) : 0u);
    }
    return ~crc;
}

static bool read_bank(uint32_t address)
{
    spiflash_read(address, &scratch, sizeof(scratch));
    return scratch.magic == CATALOG_MAGIC && scratch.checksum == checksum(&scratch) &&
           catalog_valid(&scratch.catalog);
}

const satellite_catalog_t *satellite_catalog_load(void)
{
    active_address = 0;
    if (read_bank(FLASH_SATELLITE_CATALOG)) {
        current = scratch;
        active_address = FLASH_SATELLITE_CATALOG;
    }
    if (read_bank(FLASH_SATELLITE_BACKUP) &&
        (!active_address || (int32_t)(scratch.generation - current.generation) > 0)) {
        current = scratch;
        active_address = FLASH_SATELLITE_BACKUP;
    }
    if (!active_address)
        memset(&current, 0, sizeof(current));
    return &current.catalog;
}

bool satellite_catalog_install(const uint8_t *payload)
{
    satellite_catalog_load();
    memcpy(&scratch.catalog, payload, sizeof(scratch.catalog));
    if (!catalog_valid(&scratch.catalog))
        return false;
    if (active_address && memcmp(&current.catalog, &scratch.catalog, sizeof(current.catalog)) == 0)
        return true;
    scratch.magic = CATALOG_MAGIC;
    scratch.generation = current.generation + 1u;
    scratch.checksum = checksum(&scratch);
    uint32_t expected = scratch.checksum;
    uint32_t address = active_address == FLASH_SATELLITE_CATALOG ?
                       FLASH_SATELLITE_BACKUP : FLASH_SATELLITE_CATALOG;
    spiflash_erase_sector(address);
    /* Write the marker once the payload is complete. The previous bank stays readable. */
    spiflash_program(address + sizeof(scratch.magic), &scratch.checksum,
                     sizeof(scratch) - sizeof(scratch.magic));
    spiflash_program(address, &scratch.magic, sizeof(scratch.magic));
    return read_bank(address) && scratch.checksum == expected;
}
