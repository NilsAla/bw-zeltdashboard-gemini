#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include "config.h"

struct NetConfig {
    char wifi_ssid[64];
    char wifi_pass[64];
    char mqtt_host[64];
    uint16_t mqtt_port;
    char mqtt_user[64];
    char mqtt_pass[64];
    char mqtt_prefix[32];
    bool touch_flip; // Optional 180-deg touch flip for inverted mounting
};

struct PotState {
    uint8_t id;                       // 1..6
    char name[PLANT_NAME_LEN];        // Optional custom plant name ("" -> "P1".."P6")
    uint8_t strain_idx;               // 0..MAX_STRAINS-1
    char water_date[16];              // "05.12." or ""
    uint16_t water_ml;                // Last watered ml
    float drain_ec;                   // mS/cm (<= 0 means unmeasured)
    float drain_ph;                   // pH    (<= 0 means unmeasured)
    char topped_date[16];             // "28.11." or ""
};

struct ClimateHistory {
    uint8_t count;         // 0..24 valid hourly entries (oldest -> newest)
    float temp[24];        // °C
    float rh[24];          // %
    float vpd[24];         // kPa
    uint8_t day[24];       // 1 = Lichtphase (18h), 0 = Dunkelphase (6h)
};

// MarsPro Controller Climate Targets & Alarm Bands (configFile.target & configFile.alarm)
struct ClimateLimits {
    bool synced;           // true once received from MarsPro via HA
    bool day_target;       // MarsPro isDayEnvTarget (active regulation phase)
    int8_t temp_day;       // 10..40 °C
    int8_t temp_night;     // 10..40 °C
    int8_t temp_deadband;  // 1..10 °C
    int8_t humi_day;       // 20..95 %
    int8_t humi_night;     // 20..95 %
    int8_t humi_deadband;  // 1..20 %
    int8_t alarm_temp_min; // 0..50 °C
    int8_t alarm_temp_max; // 0..50 °C
    int8_t alarm_humi_min; // 0..100 %
    int8_t alarm_humi_max; // 0..100 %
    float alarm_vpd_min;   // 0.0..3.0 kPa (step 0.1)
    float alarm_vpd_max;   // 0.0..3.0 kPa (step 0.1)
    char day_start[8];     // Optional "17:00"
    char day_end[8];       // Optional "11:00"
};

struct AppState {
    // Live climate (Mars Hydro)
    bool climate_valid;
    float temp_c;
    float humidity_pct;
    float vpd_kpa;
    bool is_day;           // binary_sensor day_sensor (true = Lichtphase, false = Dunkelphase)
    bool light_on;
    uint8_t exhaust_pct;   // Abluft %
    uint8_t circ_pct;      // Umluft %
    uint8_t grow_week;     // Default 4

    // MarsPro targets & alarm bands
    ClimateLimits limits;

    // 24h ring buffer
    ClimateHistory history;

    // 6 Pots & Strain Catalog (up to MAX_STRAINS configurable strains)
    bool plants_local_saved;
    char strains[MAX_STRAINS][STRAIN_NAME_LEN];
    char strain_a[STRAIN_NAME_LEN];
    char strain_b[STRAIN_NAME_LEN];
    PotState pots[6];

    // Fertilizer calculator state (Athena Pro Powder)
    uint8_t mix_index;     // 0=A (W1/Spülen), 1=B (W2-3), 2=C (W4+, Default)
    float feed_ec;         // Active input EC (1.1 / 1.5 / 1.9)
    uint16_t mix_liters;   // Current water volume in calculator (L)

    // Timers (synced from HA, ticked locally via millis())
    bool saucer_active;
    bool saucer_done;
    uint8_t saucer_pot;
    uint32_t saucer_rem_s;
    uint32_t saucer_sync_ms;

    bool canister_active;
    bool canister_expired;
    uint32_t canister_rem_s;
    uint32_t canister_sync_ms;

    // Calibration pens (days remaining)
    int16_t ph_cal_days;
    int16_t ec_cal_days;

    // Connectivity
    bool wifi_connected;
    bool ap_mode;
    bool mqtt_connected;
    bool ota_in_progress;
    uint8_t ota_progress_pct;
    char ip_str[20];

    // Dirty flags for fast, glitch-free LVGL redraws
    bool dirty_climate;
    bool dirty_history;
    bool dirty_pots;
    bool dirty_timers;
    bool dirty_net;

    void syncLegacyStrains() {
        strncpy(strain_a, strains[0][0] ? strains[0] : "Sorte A", sizeof(strain_a) - 1);
        strain_a[sizeof(strain_a) - 1] = '\0';
        strncpy(strain_b, strains[1][0] ? strains[1] : "Sorte B", sizeof(strain_b) - 1);
        strain_b[sizeof(strain_b) - 1] = '\0';
    }

    void initDefaults() {
        memset(this, 0, sizeof(AppState));
        climate_valid = false;
        temp_c = 0.0f;
        humidity_pct = 0.0f;
        vpd_kpa = 0.0f;
        is_day = true;
        light_on = true;
        exhaust_pct = 0;
        circ_pct = 0;
        grow_week = 4;

        limits.synced = false;
        limits.day_target = true;
        limits.temp_day = CLIMATE_TEMP_TGT_DAY;
        limits.temp_night = CLIMATE_TEMP_TGT_NIGHT;
        limits.temp_deadband = CLIMATE_TEMP_DEADBAND;
        limits.humi_day = CLIMATE_RH_TGT_DAY;
        limits.humi_night = CLIMATE_RH_TGT_NIGHT;
        limits.humi_deadband = CLIMATE_RH_DEADBAND;
        limits.alarm_temp_min = (int8_t)CLIMATE_TEMP_GOOD_MIN;
        limits.alarm_temp_max = (int8_t)CLIMATE_TEMP_GOOD_MAX;
        limits.alarm_humi_min = (int8_t)CLIMATE_RH_GOOD_MIN;
        limits.alarm_humi_max = (int8_t)CLIMATE_RH_GOOD_MAX;
        limits.alarm_vpd_min = CLIMATE_VPD_GOOD_MIN;
        limits.alarm_vpd_max = CLIMATE_VPD_GOOD_MAX;

        plants_local_saved = false;
        strncpy(strains[0], "Sorte A", STRAIN_NAME_LEN - 1);
        strncpy(strains[1], "Sorte B", STRAIN_NAME_LEN - 1);
        syncLegacyStrains();

        for (uint8_t i = 0; i < 6; ++i) {
            pots[i].id = i + 1;
            pots[i].name[0] = '\0';
            pots[i].strain_idx = (i < 3) ? 0 : 1;
            pots[i].drain_ec = 0.0f;
            pots[i].drain_ph = 0.0f;
        }

        mix_index = 2; // Start in Woche 4+ (Mix C)
        feed_ec = NUTRIENT_MIXES[2].target_ec;
        mix_liters = 10;

        ph_cal_days = PH_CAL_INTERVAL_D;
        ec_cal_days = EC_CAL_INTERVAL_D;

        strncpy(ip_str, "0.0.0.0", sizeof(ip_str) - 1);
        dirty_climate = dirty_history = dirty_pots = dirty_timers = dirty_net = true;
    }

    int8_t activeTargetTemp() const {
        bool day = limits.synced ? limits.day_target : is_day;
        return day ? limits.temp_day : limits.temp_night;
    }

    int8_t activeTargetHumi() const {
        bool day = limits.synced ? limits.day_target : is_day;
        return day ? limits.humi_day : limits.humi_night;
    }

    uint8_t getPotStrainIdx(uint8_t potIdx) const {
        if (potIdx >= 6) return 0;
        uint8_t si = pots[potIdx].strain_idx;
        if (si < MAX_STRAINS && strains[si][0] != '\0') return si;
        for (uint8_t i = 0; i < MAX_STRAINS; ++i) {
            if (strains[i][0] != '\0') return i;
        }
        return 0;
    }

    const char *getStrainName(uint8_t strainIdx) const {
        if (strainIdx < MAX_STRAINS && strains[strainIdx][0] != '\0') {
            return strains[strainIdx];
        }
        return (strainIdx == 1) ? "Sorte B" : "Sorte A";
    }

    const char *getPotStrainName(uint8_t potIdx) const {
        return getStrainName(getPotStrainIdx(potIdx));
    }

    void getPotDisplayName(uint8_t potIdx, char *out, size_t outSize) const {
        if (!out || outSize == 0) return;
        if (potIdx >= 6) {
            out[0] = '\0';
            return;
        }
        if (pots[potIdx].name[0] != '\0') {
            strncpy(out, pots[potIdx].name, outSize - 1);
            out[outSize - 1] = '\0';
        } else {
            snprintf(out, outSize, "P%u", (unsigned)(potIdx + 1));
        }
    }

    uint8_t getStrainCount() const {
        uint8_t n = 0;
        for (uint8_t i = 0; i < MAX_STRAINS; ++i) {
            if (strains[i][0] != '\0') n++;
        }
        return n;
    }

    uint32_t currentSaucerRemSec(uint32_t now_ms) const {
        if (!saucer_active) return 0;
        uint32_t elapsed_s = (now_ms - saucer_sync_ms) / 1000UL;
        return (elapsed_s >= saucer_rem_s) ? 0 : (saucer_rem_s - elapsed_s);
    }

    uint32_t currentCanisterRemSec(uint32_t now_ms) const {
        if (!canister_active) return 0;
        uint32_t elapsed_s = (now_ms - canister_sync_ms) / 1000UL;
        return (elapsed_s >= canister_rem_s) ? 0 : (canister_rem_s - elapsed_s);
    }

    bool isPotSaltAlarm(uint8_t idx) const {
        if (idx >= 6) return false;
        float ec = pots[idx].drain_ec;
        return (ec > 0.01f) && ((ec - feed_ec) >= SALT_DELTA_ALARM - 0.005f);
    }

    bool isPotPhAlarm(uint8_t idx) const {
        if (idx >= 6) return false;
        float ph = pots[idx].drain_ph;
        return (ph > 0.01f) && (ph < DRAIN_PH_MIN - 0.005f || ph > DRAIN_PH_MAX + 0.005f);
    }
};

extern AppState g_state;
extern NetConfig g_net_cfg;
