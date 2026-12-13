// SPDX-License-Identifier: Apache-2.0
#include <stdio.h>
#include <string.h>
#include "app.h"
#include "radio.h"
#include "satellite/doppler.h"
#include "satellite/pass.h"
#include "satellite_catalog.h"
#include "settings.h"
#include "system.h"
#include "ui.h"

#define UPDATE_MS 1000u
#define GPS_MAX_AGE_MS 5000u
#define RX_DEADBAND_10HZ 25u

static const satellite_catalog_t *catalog;
static satellite_orbit_t orbit;
static satellite_pass_search_t search;
static uint8_t selected;
static bool tracking, tuned, search_started, orbit_valid;
static uint32_t last_update_ms;

static bool current_utc(int64_t *utc)
{
    if (!g_set.gps_on || !g_gps.valid || g_ticks_ms - g_gps_rmc_ms > GPS_MAX_AGE_MS ||
        g_gps.hh > 23u || g_gps.mm > 59u || g_gps.ss > 59u)
        return false;
    static const uint16_t month_offsets[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365};
    unsigned year = 2000u + g_gps.year;
    unsigned month = g_gps.mon;
    bool leap = year % 4u == 0;
    if (!month || month > 12u || !g_gps.day ||
        g_gps.day > month_offsets[month] - month_offsets[month - 1u] + (leap && month == 2u))
        return false;
    int64_t years = year - 2000u;
    int64_t days = 10957 + 365 * years + (years + 3) / 4 + month_offsets[month - 1u] +
                   (leap && month > 2u) + g_gps.day - 1u;
    *utc = days * 86400 + 3600 * g_gps.hh + 60 * g_gps.mm + g_gps.ss +
           (g_ticks_ms - g_gps_rmc_ms) / 1000u;
    return true;
}

static void restore_channel(void)
{
    if (tuned && g_radio.state != RS_TX) {
        tuned = false;
        app_retune();
    }
}

static void select_entry(void)
{
    search_started = false;
    tracking = false;
    restore_channel();
    orbit_valid = catalog->count && satellite_entry_orbit(&catalog->entries[selected], &orbit);
    last_update_ms = g_ticks_ms - UPDATE_MS;
}

static void satellite_enter(void)
{
    g_radio.satellite_rx = 1;
    catalog = satellite_catalog_load();
    if (selected >= catalog->count) selected = 0;
    select_entry();
    ui_title("Satelites FM");
    ui_footer("^v Elegir   MENU Doppler   EXIT");
}

static void satellite_leave(void)
{
    restore_channel();
    g_radio.satellite_rx = 0;
}

static void satellite_key(key_event_t *event)
{
    if (event->ev != EV_PRESS) return;
    if (event->key == KEY_EXIT) {
        app_goto(SCR_MENU);
    } else if (catalog->count && (event->key == KEY_UP || event->key == KEY_DOWN)) {
        selected = (uint8_t)((selected + catalog->count + (event->key == KEY_UP ? 1 : -1)) % catalog->count);
        select_entry();
    } else if (orbit_valid && event->key == KEY_MENU) {
        tracking = !tracking;
        if (!tracking) restore_channel();
        last_update_ms = g_ticks_ms - UPDATE_MS;
    }
}

static void apply_downlink(uint32_t downlink_hz)
{
    if (g_radio.state == RS_TX) return;
    if (radio_band_of(downlink_hz / 10u) < 0) {
        restore_channel();
        return;
    }
    const uint32_t frequency = downlink_hz / 10u;
    const uint32_t previous = g_radio.cur.rx;
    const uint32_t delta = frequency > previous ? frequency - previous : previous - frequency;
    if (!tuned || delta >= RX_DEADBAND_10HZ) {
        channel_t channel;
        channel_default(&channel, frequency);
        ch_set_narrow(&channel, 1);
        g_radio.auto_rx = 0;
        radio_tune(&channel);
        tuned = true;
    }
}

static void satellite_tick(void)
{
    int64_t utc = 0;
    bool gps_valid = current_utc(&utc);
    bool fresh = gps_valid && orbit_valid && satellite_orbit_is_fresh(&orbit, utc);
    int32_t altitude = g_gps.alt_dm / 10;
    if (!fresh || (search_started && search.status == SATELLITE_PASS_COMPLETE && search.pass_valid &&
                   utc >= search.pass.los_s) ||
        (search_started && (utc < search.start_s || utc - search.start_s > 300)))
        search_started = false;
    if (!search_started && fresh) {
        search_started = satellite_pass_search_begin(&search, &orbit, utc, 24, g_gps.lat_e7,
                                                     g_gps.lon_e7, altitude);
    }
    if (search_started && search.status == SATELLITE_PASS_PENDING)
        satellite_pass_search_step(&search, &orbit, search.latitude_e7, search.longitude_e7,
                                   search.altitude_m, 8);
    if (!fresh) restore_channel();
    if (g_ticks_ms - last_update_ms < UPDATE_MS) return;
    last_update_ms = g_ticks_ms;

    lcd_fill(0, 46, LCD_W, 240, UI_BG);
    if (!catalog->count) {
        lcd_text(8, 58, "Carga datos TLE por cable", &FONT_SMALL, UI_WARN, UI_BG);
        return;
    }
    const satellite_entry_t *entry = &catalog->entries[selected];
    lcd_text(8, 54, entry->name, &FONT_MEDIUM, UI_FG, UI_BG);
    if (!fresh) {
        lcd_text(8, 90, gps_valid ? "TLE vencido o invalido" : "Esperando GPS y hora UTC",
                 &FONT_SMALL, UI_WARN, UI_BG);
        return;
    }
    satellite_observation_t observation;
    if (!satellite_orbit_observe(&orbit, utc, g_gps.lat_e7, g_gps.lon_e7, altitude, &observation)) {
        restore_channel();
        lcd_text(8, 90, "Posicion no disponible", &FONT_SMALL, UI_WARN, UI_BG);
        return;
    }
    satellite_doppler_targets_t target;
    if (!satellite_doppler_calculate(entry->downlink_hz, 0, observation.range_rate_cm_s, 10, &target)) {
        restore_channel();
        return;
    }
    bool visible = observation.elevation_tenths_deg >= 0;
    if (tracking && visible) apply_downlink(target.rx_hz);
    else restore_channel();

    char line[44];
    snprintf(line, sizeof(line), "Az %u.%u   El %s%u.%u", observation.azimuth_tenths_deg / 10u,
             observation.azimuth_tenths_deg % 10u, visible ? "" : "-",
             (unsigned)(visible ? observation.elevation_tenths_deg : -observation.elevation_tenths_deg) / 10u,
             (unsigned)(visible ? observation.elevation_tenths_deg : -observation.elevation_tenths_deg) % 10u);
    lcd_text(8, 88, line, &FONT_SMALL, UI_FG, UI_BG);
    if (search_started && search.pass_valid) {
        unsigned aos = satellite_pass_eta_minutes(search.pass.aos_s, utc);
        unsigned los = satellite_pass_eta_minutes(search.pass.los_s, utc);
        snprintf(line, sizeof(line), "AOS %u:%02u   LOS %u:%02u", aos / 60u, aos % 60u, los / 60u, los % 60u);
    } else {
        snprintf(line, sizeof(line), "%s", search.status == SATELLITE_PASS_COMPLETE ?
                 "Sin pase en 24 h" : "Calculando pase...");
    }
    lcd_text(8, 112, line, &FONT_SMALL, UI_DIM, UI_BG);
    snprintf(line, sizeof(line), "RX %lu.%05lu MHz", (unsigned long)(target.rx_hz / 1000000u),
             (unsigned long)((target.rx_hz % 1000000u) / 10u));
    lcd_text(8, 140, line, &FONT_SMALL, UI_FG, UI_BG);
    lcd_text(8, 164, tuned ? "Doppler RX activo" : tracking ? "Doppler RX en espera" : "Doppler RX apagado",
             &FONT_SMALL, tuned ? C_GREEN : UI_DIM, UI_BG);
}

const screen_ops_t scr_satellite = {satellite_enter, satellite_key, satellite_tick, satellite_leave};
