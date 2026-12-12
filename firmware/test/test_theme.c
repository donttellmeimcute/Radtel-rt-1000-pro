/* El archivo de ajustes conserva su formato v4 con ambos temas. */
#include "settings.h"
#include "spiflash.h"
#include "system.h"
#include "theme.h"
#include "ui.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static settings_t image;
volatile uint32_t g_ticks_ms;

void spiflash_read(uint32_t addr, void *dst, uint32_t len)
{
    (void)addr;
    assert(len == sizeof(image));
    memcpy(dst, &image, len);
}

void spiflash_write(uint32_t addr, const void *src, uint32_t len)
{
    (void)addr;
    assert(len == sizeof(image));
    memcpy(&image, src, len);
}

void channel_default(channel_t *ch, uint32_t f) { ch->rx = ch->tx = f; }
int zone_channel(uint8_t z, uint16_t pos) { (void)z; (void)pos; return -1; }

/* CRC del registro anterior, sin depender del código que lo lee. */
static uint32_t checksum(size_t n)
{
    const uint8_t *data = (const uint8_t *)&image;
    uint32_t value = UINT32_MAX;
    for (size_t i = 0; i < n; i++) {
        value ^= data[i];
        for (int j = 0; j < 8; j++)
            value = (value >> 1) ^ (value & 1 ? 0xedb88320u : 0u);
    }
    return ~value;
}

int main(void)
{
    for (unsigned c = 0; c <= UINT16_MAX; c++) {
        assert(theme_color(THEME_ORIGINAL, c) == c);
        assert((theme_color(THEME_NIGHT_GREEN, c) & ~C_GREEN) == 0);
    }
    assert(theme_color(THEME_NIGHT_GREEN, UI_BG) == C_BLACK);
    assert(theme_color(THEME_NIGHT_GREEN, UI_FG) > theme_color(THEME_NIGHT_GREEN, UI_SEL_BG));
    assert(theme_color(THEME_NIGHT_GREEN, UI_ACCENT) > theme_color(THEME_NIGHT_GREEN, UI_SEL_BG));
    assert(theme_color(THEME_NIGHT_GREEN, C_RED) != theme_color(THEME_NIGHT_GREEN, C_GREEN));
    settings_defaults();
    assert(g_set.theme == THEME_ORIGINAL);
    g_set.brightness = 2;
    settings_auto_set(CHANNEL_COUNT - 1, 1);
    g_set.theme = THEME_NIGHT_GREEN;
    settings_mark_dirty();
    g_ticks_ms += 3100;
    settings_service();
    settings_defaults();
    settings_load();
    assert(g_set.theme == THEME_NIGHT_GREEN && g_set.brightness == 2);
    assert(settings_auto_enabled(CHANNEL_COUNT - 1));
    image.theme_tag = 0xff;
    image.crc = checksum(756);
    settings_load();
    assert(g_set.theme == THEME_ORIGINAL && g_set.brightness == 2);
    assert(settings_auto_enabled(CHANNEL_COUNT - 1));
    image.version = 3;
    image.size = 624;
    image.v3_crc = checksum(620);
    settings_load();
    assert(g_set.theme == THEME_ORIGINAL && g_set.brightness == 2);
    assert(!settings_auto_enabled(CHANNEL_COUNT - 1));
    puts("Tema original, verde nocturno y ajustes v3/v4 OK");
    return 0;
}
