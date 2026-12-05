#include "ui_manager.h"
#include "config.h"
#include "app_state.h"
#include "mqtt_client.h"
#include "net_manager.h"
#include "display_hal.h"
#include "bw_fonts.h"
#include "bw_logo_assets.h"

#include <Arduino.h>
#include <lvgl.h>
#include <math.h>
#include <stdio.h>

namespace {

// =============================================================================
// Color helpers
// =============================================================================
static inline lv_color_t cBg()        { return lv_color_hex(BW_HEX_BG); }
static inline lv_color_t cSurface()   { return lv_color_hex(BW_HEX_SURFACE); }
static inline lv_color_t cCard()      { return lv_color_hex(BW_HEX_CARD); }
static inline lv_color_t cCardAlt()   { return lv_color_hex(BW_HEX_CARD_ALT); }
static inline lv_color_t cBorder()    { return lv_color_hex(BW_HEX_BORDER); }
static inline lv_color_t cLime()      { return lv_color_hex(BW_HEX_LIME); }
static inline lv_color_t cViolet()    { return lv_color_hex(BW_HEX_VIOLET); }
static inline lv_color_t cCyan()      { return lv_color_hex(BW_HEX_CYAN); }
static inline lv_color_t cText()      { return lv_color_hex(BW_HEX_TEXT); }
static inline lv_color_t cDim()       { return lv_color_hex(BW_HEX_TEXT_DIM); }
static inline lv_color_t cWarn()      { return lv_color_hex(BW_HEX_WARN); }
static inline lv_color_t cDayBand()   { return lv_color_hex(BW_HEX_DAY_BAND); }
static inline lv_color_t cNightBand() { return lv_color_hex(BW_HEX_NIGHT_BAND); }
static inline lv_color_t cBadDay()    { return lv_color_hex(BW_HEX_BAD_DAY); }
static inline lv_color_t cBadNight()  { return lv_color_hex(BW_HEX_BAD_NIGHT); }

static inline lv_color_t strainColor(uint8_t strainIdx) {
    return lv_color_hex(STRAIN_HEX_COLORS[strainIdx < MAX_STRAINS ? strainIdx : 0]);
}

static void styleNoChrome(lv_obj_t *obj) {
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_radius(obj, 0, 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
}

static lv_obj_t *makeCard(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h, lv_coord_t radius = 12) {
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_bg_color(obj, cCard(), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(obj, cBorder(), 0);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

static lv_obj_t *makeButton(
    lv_obj_t *parent,
    lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h,
    const char *text, const lv_font_t *font,
    lv_color_t bg, lv_color_t fg, lv_color_t borderCol, lv_coord_t borderW = 1, lv_coord_t radius = 10
) {
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_size(btn, w, h);
    lv_obj_set_style_bg_color(btn, bg, 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(btn, cCardAlt(), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(btn, borderCol, 0);
    lv_obj_set_style_border_width(btn, borderW, 0);
    lv_obj_set_style_radius(btn, radius, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_pad_all(btn, 0, 0);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, font, 0);
    lv_obj_set_style_text_color(lbl, fg, 0);
    lv_obj_center(lbl);
    return btn;
}

// =============================================================================
// Splash & OTA screen objects
// =============================================================================
lv_obj_t *s_splash_scr = nullptr;
lv_obj_t *s_splash_sub = nullptr;

lv_obj_t *s_ota_overlay = nullptr;
lv_obj_t *s_ota_bar = nullptr;
lv_obj_t *s_ota_lbl = nullptr;

// =============================================================================
// Dashboard root & Chrome
// =============================================================================
lv_obj_t *s_dash_scr = nullptr;
lv_obj_t *s_lbl_week = nullptr;
lv_obj_t *s_btn_saucer_pill = nullptr;
lv_obj_t *s_lbl_saucer_pill = nullptr;
lv_obj_t *s_pill_phase = nullptr;
lv_obj_t *s_lbl_phase = nullptr;
lv_obj_t *s_dot_net = nullptr;

// Bottom 3 tabs
uint8_t s_active_tab = 0; // 0=ZELT, 1=KLIMA, 2=DÜNGER
lv_obj_t *s_pages[3] = {nullptr, nullptr, nullptr};
lv_obj_t *s_tab_btns[3] = {nullptr, nullptr, nullptr};
lv_obj_t *s_tab_lbls[3] = {nullptr, nullptr, nullptr};

// =============================================================================
// Tab 1: ZELT
// =============================================================================
lv_obj_t *s_card_kpi[3] = {};
lv_obj_t *s_lbl_kpi_title[3] = {};
lv_obj_t *s_lbl_temp = nullptr;
lv_obj_t *s_lbl_rh = nullptr;
lv_obj_t *s_lbl_vpd = nullptr;
lv_obj_t *s_lbl_legend_a = nullptr;
lv_obj_t *s_lbl_legend_b = nullptr;

struct PotTileWidgets {
    lv_obj_t *card;
    lv_obj_t *lbl_id;
    lv_obj_t *lbl_badge;
    lv_obj_t *lbl_strain;
    lv_obj_t *lbl_ec;
    lv_obj_t *lbl_unit;
    lv_obj_t *lbl_date;
};
PotTileWidgets s_pot_tiles[6];

// =============================================================================
// Tab 2: KLIMA (switchbar: immer nur 1 Messwert gleichzeitig + Achsenbeschriftung)
// =============================================================================
uint8_t s_chart_metric = 0; // 0=TEMP, 1=RLF, 2=VPD
bool s_chart_12h = false;
lv_obj_t *s_btn_metric[3] = {};
lv_obj_t *s_btn_24h = nullptr;
lv_obj_t *s_btn_12h = nullptr;
lv_obj_t *s_lbl_chart_title = nullptr;
lv_obj_t *s_lbl_chart_minmax = nullptr;
lv_obj_t *s_chart = nullptr;
lv_chart_series_t *s_ser_active = nullptr;
lv_obj_t *s_lbl_chart_y[5] = {};
lv_obj_t *s_lbl_chart_x[5] = {};
lv_obj_t *s_lbl_chart_empty = nullptr;
lv_obj_t *s_lbl_exhaust_val = nullptr;
lv_obj_t *s_bar_exhaust = nullptr;
lv_obj_t *s_lbl_circ_val = nullptr;
lv_obj_t *s_bar_circ = nullptr;

// Visible day/night flags & active Y-scale / Soll thresholds for chart rendering
uint8_t s_band_count = 0;
uint8_t s_band_day[24] = {};
lv_coord_t s_chart_y_min = 160;
lv_coord_t s_chart_y_max = 320;
lv_coord_t s_chart_good_min = 200;
lv_coord_t s_chart_good_max = 280;
bool s_chart_has_target = false;
lv_coord_t s_chart_target_val = 260;

// =============================================================================
// Tab 3: DÜNGER
// =============================================================================
lv_obj_t *s_btn_week_mix[3] = {};
lv_obj_t *s_lbl_liters = nullptr;
lv_obj_t *s_lbl_core_g = nullptr;
lv_obj_t *s_lbl_core_rate = nullptr;
lv_obj_t *s_lbl_grow_g = nullptr;
lv_obj_t *s_lbl_grow_rate = nullptr;
lv_obj_t *s_lbl_target_ph = nullptr;
lv_obj_t *s_lbl_target_ec = nullptr;

lv_obj_t *s_card_canister = nullptr;
lv_obj_t *s_lbl_canister_val = nullptr;

lv_obj_t *s_card_ph_cal = nullptr;
lv_obj_t *s_lbl_ph_cal = nullptr;
lv_obj_t *s_card_ec_cal = nullptr;
lv_obj_t *s_lbl_ec_cal = nullptr;

// =============================================================================
// Modals (Pot Modal, Calibration Confirm Modal, System/Info Modal)
// =============================================================================
lv_obj_t *s_pot_modal = nullptr;
uint8_t s_modal_pot_idx = 0;
uint8_t s_modal_mode = 0; // 0=WASSER, 1=DRAIN, 2=SORTE
uint16_t s_modal_water_ml = 0;
float s_modal_drain_ec = 1.9f;
float s_modal_drain_ph = 5.8f;

lv_obj_t *s_pm_badge_id = nullptr;
lv_obj_t *s_pm_lbl_id = nullptr;
lv_obj_t *s_pm_btn_strain = nullptr;
lv_obj_t *s_pm_lbl_pot_name = nullptr;
lv_obj_t *s_pm_lbl_strain = nullptr;
lv_obj_t *s_pm_lbl_topped = nullptr;
lv_obj_t *s_pm_btn_water_tab = nullptr;
lv_obj_t *s_pm_btn_drain_tab = nullptr;
lv_obj_t *s_pm_btn_strain_tab = nullptr;
lv_obj_t *s_pm_panel_water = nullptr;
lv_obj_t *s_pm_panel_drain = nullptr;
lv_obj_t *s_pm_panel_strain = nullptr;
lv_obj_t *s_pm_strain_btns[MAX_STRAINS] = {};
lv_obj_t *s_pm_strain_lbls[MAX_STRAINS] = {};
uint8_t s_pm_btn_strain_slot[MAX_STRAINS] = {};
lv_obj_t *s_pm_lbl_strain_hint = nullptr;
lv_obj_t *s_pm_lbl_ml = nullptr;
lv_obj_t *s_pm_lbl_last_w = nullptr;
lv_obj_t *s_pm_lbl_ec = nullptr;
lv_obj_t *s_pm_lbl_ec_delta = nullptr;
lv_obj_t *s_pm_lbl_ph = nullptr;
lv_obj_t *s_pm_lbl_ph_status = nullptr;
lv_obj_t *s_pm_btn_ok = nullptr;

lv_obj_t *s_cal_modal = nullptr;
lv_obj_t *s_cal_lbl_title = nullptr;
lv_obj_t *s_cal_lbl_desc = nullptr;
bool s_cal_is_ph = true;

lv_obj_t *s_info_modal = nullptr;
lv_obj_t *s_info_lbl_body = nullptr;

// MarsPro Climate Thresholds & Targets Modal
lv_obj_t *s_climate_modal = nullptr;
uint8_t s_cm_tab = 0; // 0=TEMP, 1=RLF, 2=VPD
ClimateLimits s_cm_draft;
lv_obj_t *s_cm_lbl_sub = nullptr;
lv_obj_t *s_cm_tab_btns[3] = {};
lv_obj_t *s_cm_panels[3] = {};
lv_obj_t *s_cm_lbl_temp[5] = {}; // Day, Night, Deadband, Alarm Min, Alarm Max
lv_obj_t *s_cm_lbl_humi[5] = {}; // Day, Night, Deadband, Alarm Min, Alarm Max
lv_obj_t *s_cm_lbl_vpd_min = nullptr;
lv_obj_t *s_cm_lbl_vpd_max = nullptr;
lv_obj_t *s_cm_btn_save = nullptr;

uint32_t s_last_timer_tick_ms = 0;

// Forward declarations
static void refreshClimate();
static void refreshHistory();
static void refreshPots();
static void refreshTimers();
static void refreshNet();
static void refreshFertilizerCalc();
static void refreshPotModalValues();
static void refreshClimateModalValues();
static void openClimateModal(uint8_t tab);

// =============================================================================
// Tab Switching
// =============================================================================
static void selectTab(uint8_t tab) {
    if (tab > 2) return;
    s_active_tab = tab;
    for (uint8_t i = 0; i < 3; ++i) {
        if (i == tab) {
            lv_obj_clear_flag(s_pages[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_bg_color(s_tab_btns[i], cLime(), 0);
            lv_obj_set_style_border_color(s_tab_btns[i], cLime(), 0);
            lv_obj_set_style_text_color(s_tab_lbls[i], cBg(), 0);
        } else {
            lv_obj_add_flag(s_pages[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_bg_color(s_tab_btns[i], cCard(), 0);
            lv_obj_set_style_border_color(s_tab_btns[i], cBorder(), 0);
            lv_obj_set_style_text_color(s_tab_lbls[i], cDim(), 0);
        }
    }
    if (tab == 1) {
        lv_chart_refresh(s_chart);
    }
}

static void onTabClick(lv_event_t *e) {
    uint8_t tab = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    selectTab(tab);
}

// =============================================================================
// Info / System Modal (Tap on Blütenwerk Logo in Top Bar)
// =============================================================================
static void updateInfoModalText() {
    if (!s_info_lbl_body) return;
    char buf[360];
    snprintf(
        buf, sizeof(buf),
        "Web:    http://%s.local\n"
        "Sorten: http://%s.local/plants\n"
        "OTA:    http://%s.local/ota\n"
        "IP:       %s\n"
        "WLAN:  %s\n"
        "MQTT:  %s (%s:%u)\n"
        "Licht:  %s · BL %u%% · v%s",
        MDNS_HOSTNAME,
        MDNS_HOSTNAME,
        MDNS_HOSTNAME,
        g_state.ip_str,
        g_state.wifi_connected ? g_net_cfg.wifi_ssid : (g_state.ap_mode ? AP_SSID " (AP)" : "Getrennt"),
        g_state.mqtt_connected ? "Verbunden" : "Offline",
        g_net_cfg.mqtt_host[0] ? g_net_cfg.mqtt_host : "—",
        g_net_cfg.mqtt_port,
        g_state.is_day ? "18h Licht" : "6h Dunkel",
        DisplayHal::getCurrentBacklightPercent(),
        FW_VERSION
    );
    lv_label_set_text(s_info_lbl_body, buf);
}

static void onBrandClick(lv_event_t * /*e*/) {
    updateInfoModalText();
    lv_obj_clear_flag(s_info_modal, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_info_modal);
}

static void onInfoClose(lv_event_t * /*e*/) {
    lv_obj_add_flag(s_info_modal, LV_OBJ_FLAG_HIDDEN);
}

static void onInfoStartAp(lv_event_t * /*e*/) {
    NetManager::startSetupAP();
    updateInfoModalText();
}

static void onSaucerPillClick(lv_event_t * /*e*/) {
    g_state.saucer_active = false;
    g_state.saucer_done = false;
    g_state.saucer_rem_s = 0;
    g_state.dirty_timers = true;
    MqttBridge::sendSaucerAck();
}

// =============================================================================
// Pot Modal Logic
// =============================================================================
static void setPotModalMode(uint8_t mode) {
    if (mode > 2) mode = 0;
    s_modal_mode = mode;

    uint8_t activeSi = g_state.getPotStrainIdx(s_modal_pot_idx);
    lv_color_t activeStrainCol = strainColor(activeSi);

    lv_obj_t *panels[3] = {s_pm_panel_water, s_pm_panel_drain, s_pm_panel_strain};
    lv_obj_t *tabs[3]   = {s_pm_btn_water_tab, s_pm_btn_drain_tab, s_pm_btn_strain_tab};
    lv_color_t cols[3]  = {cLime(), cViolet(), activeStrainCol};

    for (uint8_t i = 0; i < 3; ++i) {
        if (i == mode) {
            lv_obj_clear_flag(panels[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_bg_color(tabs[i], cols[i], 0);
            lv_obj_set_style_border_color(tabs[i], cols[i], 0);
            lv_obj_set_style_text_color(lv_obj_get_child(tabs[i], 0), cBg(), 0);
        } else {
            lv_obj_add_flag(panels[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_bg_color(tabs[i], cCard(), 0);
            lv_obj_set_style_border_color(tabs[i], cBorder(), 0);
            lv_obj_set_style_text_color(lv_obj_get_child(tabs[i], 0), cDim(), 0);
        }
    }

    lv_obj_set_style_bg_color(s_pm_btn_ok, cols[mode], 0);
    lv_obj_set_style_border_color(s_pm_btn_ok, cols[mode], 0);
    lv_label_set_text(lv_obj_get_child(s_pm_btn_ok, 0), (mode == 2) ? "FERTIG" : "OK · SPEICHERN");

    refreshPotModalValues();
}

static void refreshPotModalValues() {
    const PotState &p = g_state.pots[s_modal_pot_idx];
    uint8_t activeSi = g_state.getPotStrainIdx(s_modal_pot_idx);
    lv_color_t strainCol = strainColor(activeSi);

    char buf[64];
    snprintf(buf, sizeof(buf), "P%u", p.id);
    lv_label_set_text(s_pm_lbl_id, buf);
    lv_obj_set_style_bg_color(s_pm_badge_id, strainCol, 0);

    // Header strain & plant name button
    lv_obj_set_style_border_color(s_pm_btn_strain, strainCol, 0);
    lv_obj_set_style_text_color(s_pm_lbl_strain, strainCol, 0);
    lv_label_set_text(s_pm_lbl_strain, g_state.getStrainName(activeSi));
    if (p.name[0] != '\0') {
        lv_label_set_text(s_pm_lbl_pot_name, p.name);
        lv_obj_clear_flag(s_pm_lbl_pot_name, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_text_font(s_pm_lbl_strain, &bw_font_14, 0);
        lv_obj_align(s_pm_lbl_strain, LV_ALIGN_BOTTOM_LEFT, 10, -3);
    } else {
        lv_obj_add_flag(s_pm_lbl_pot_name, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_text_font(s_pm_lbl_strain, &bw_font_16, 0);
        lv_obj_align(s_pm_lbl_strain, LV_ALIGN_LEFT_MID, 10, 0);
    }

    if (s_modal_mode == 2) {
        lv_obj_set_style_bg_color(s_pm_btn_strain_tab, strainCol, 0);
        lv_obj_set_style_border_color(s_pm_btn_strain_tab, strainCol, 0);
        lv_obj_set_style_bg_color(s_pm_btn_ok, strainCol, 0);
        lv_obj_set_style_border_color(s_pm_btn_ok, strainCol, 0);
    }

    snprintf(buf, sizeof(buf), "Getoppt: %s", p.topped_date[0] ? p.topped_date : "Noch nie");
    lv_label_set_text(s_pm_lbl_topped, buf);

    // WASSER display
    snprintf(buf, sizeof(buf), "%u ml", s_modal_water_ml);
    lv_label_set_text(s_pm_lbl_ml, buf);
    if (p.water_date[0]) {
        snprintf(buf, sizeof(buf), "Zuletzt: %s · %u ml", p.water_date, p.water_ml);
    } else {
        snprintf(buf, sizeof(buf), "Noch nicht gegossen");
    }
    lv_label_set_text(s_pm_lbl_last_w, buf);

    // DRAIN-EC display
    snprintf(buf, sizeof(buf), "%.1f mS", s_modal_drain_ec);
    lv_label_set_text(s_pm_lbl_ec, buf);
    float delta = s_modal_drain_ec - g_state.feed_ec;
    if (delta >= SALT_DELTA_ALARM - 0.005f) {
        snprintf(buf, sizeof(buf), "Δ %+.1f · SALZSTAU!", delta);
        lv_obj_set_style_text_color(s_pm_lbl_ec, cWarn(), 0);
        lv_obj_set_style_text_color(s_pm_lbl_ec_delta, cWarn(), 0);
    } else if (delta <= SALT_DELTA_IDEAL + 0.005f) {
        snprintf(buf, sizeof(buf), "Δ %+.1f · Optimal", delta);
        lv_obj_set_style_text_color(s_pm_lbl_ec, cViolet(), 0);
        lv_obj_set_style_text_color(s_pm_lbl_ec_delta, cLime(), 0);
    } else {
        snprintf(buf, sizeof(buf), "Δ %+.1f (In %.1f)", delta, g_state.feed_ec);
        lv_obj_set_style_text_color(s_pm_lbl_ec, cText(), 0);
        lv_obj_set_style_text_color(s_pm_lbl_ec_delta, cDim(), 0);
    }
    lv_label_set_text(s_pm_lbl_ec_delta, buf);

    // DRAIN-pH display
    snprintf(buf, sizeof(buf), "%.1f", s_modal_drain_ph);
    lv_label_set_text(s_pm_lbl_ph, buf);
    bool phBad = (s_modal_drain_ph < DRAIN_PH_MIN - 0.005f || s_modal_drain_ph > DRAIN_PH_MAX + 0.005f);
    if (phBad) {
        lv_label_set_text(s_pm_lbl_ph_status, "pH-ALARM! (5.5–6.5)");
        lv_obj_set_style_text_color(s_pm_lbl_ph, cWarn(), 0);
        lv_obj_set_style_text_color(s_pm_lbl_ph_status, cWarn(), 0);
    } else {
        lv_label_set_text(s_pm_lbl_ph_status, "OK (Ziel 5.5–6.5)");
        lv_obj_set_style_text_color(s_pm_lbl_ph, cViolet(), 0);
        lv_obj_set_style_text_color(s_pm_lbl_ph_status, cLime(), 0);
    }

    // SORTE picker grid (packs configured non-empty strains cleanly into 2x4 buttons)
    uint8_t btnIdx = 0;
    for (uint8_t s = 0; s < MAX_STRAINS; ++s) {
        if (g_state.strains[s][0] == '\0') continue;
        lv_obj_t *btn = s_pm_strain_btns[btnIdx];
        lv_obj_t *lbl = s_pm_strain_lbls[btnIdx];
        s_pm_btn_strain_slot[btnIdx] = s;

        bool selected = (s == activeSi);
        lv_color_t col = strainColor(s);
        lv_obj_clear_flag(btn, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_bg_color(btn, selected ? col : cCard(), 0);
        lv_obj_set_style_border_color(btn, col, 0);
        lv_obj_set_style_border_width(btn, 2, 0);
        lv_obj_set_style_text_color(lbl, selected ? cBg() : cText(), 0);

        if (selected) {
            snprintf(buf, sizeof(buf), "✓ %s", g_state.strains[s]);
            lv_label_set_text(lbl, buf);
        } else {
            lv_label_set_text(lbl, g_state.strains[s]);
        }
        btnIdx++;
    }
    for (uint8_t b = btnIdx; b < MAX_STRAINS; ++b) {
        lv_obj_add_flag(s_pm_strain_btns[b], LV_OBJ_FLAG_HIDDEN);
    }
    if (s_pm_lbl_strain_hint) {
        if (btnIdx <= 6) lv_obj_clear_flag(s_pm_lbl_strain_hint, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(s_pm_lbl_strain_hint, LV_OBJ_FLAG_HIDDEN);
    }
}

static void openPotModal(uint8_t idx) {
    if (idx >= 6) return;
    s_modal_pot_idx = idx;
    const PotState &p = g_state.pots[idx];
    s_modal_water_ml = 0;
    s_modal_drain_ec = (p.drain_ec > 0.05f) ? p.drain_ec : g_state.feed_ec;
    s_modal_drain_ph = (p.drain_ph > 0.05f) ? p.drain_ph : TARGET_PH;
    setPotModalMode(0); // Start in WASSER tab
    lv_obj_clear_flag(s_pot_modal, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_pot_modal);
}

static void onPotTileClick(lv_event_t *e) {
    uint8_t idx = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    openPotModal(idx);
}

static void onPotModalClose(lv_event_t * /*e*/) {
    lv_obj_add_flag(s_pot_modal, LV_OBJ_FLAG_HIDDEN);
}

static void onPotModalTopped(lv_event_t * /*e*/) {
    PotState &p = g_state.pots[s_modal_pot_idx];
    strncpy(p.topped_date, "Heute", sizeof(p.topped_date) - 1);
    p.topped_date[sizeof(p.topped_date) - 1] = '\0';
    MqttBridge::sendTopped(p.id);
    g_state.dirty_pots = true;
    refreshPotModalValues();
}

static void onPotModalSwitchMode(lv_event_t *e) {
    uint8_t mode = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    setPotModalMode(mode);
}

static void onPotModalStrainSelect(lv_event_t *e) {
    uint8_t btnIdx = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    if (btnIdx >= MAX_STRAINS) return;
    uint8_t slot = s_pm_btn_strain_slot[btnIdx];
    if (slot >= MAX_STRAINS || g_state.strains[slot][0] == '\0') return;

    PotState &p = g_state.pots[s_modal_pot_idx];
    p.strain_idx = slot;
    g_state.plants_local_saved = true;
    NetManager::savePlantsConfig();
    MqttBridge::sendPotStrain(p.id, slot, g_state.getStrainName(slot), p.name);
    g_state.dirty_pots = true;
    setPotModalMode(2);
}

static void onWaterAdd(lv_event_t *e) {
    int delta = (int)(intptr_t)lv_event_get_user_data(e);
    if (delta == 0) {
        s_modal_water_ml = 0;
    } else {
        uint32_t next = (uint32_t)s_modal_water_ml + (uint32_t)delta;
        s_modal_water_ml = (next > 5000U) ? 5000U : (uint16_t)next;
    }
    refreshPotModalValues();
}

static void onDrainEcStep(lv_event_t *e) {
    int tenths = (int)(intptr_t)lv_event_get_user_data(e); // -5, -1, +1, +5
    float next = roundf((s_modal_drain_ec + tenths * 0.1f) * 10.0f) / 10.0f;
    if (next < 0.0f) next = 0.0f;
    if (next > 8.0f) next = 8.0f;
    s_modal_drain_ec = next;
    refreshPotModalValues();
}

static void onDrainPhStep(lv_event_t *e) {
    int tenths = (int)(intptr_t)lv_event_get_user_data(e); // -5, -1, +1, +5
    float next = roundf((s_modal_drain_ph + tenths * 0.1f) * 10.0f) / 10.0f;
    if (next < 3.0f) next = 3.0f;
    if (next > 9.0f) next = 9.0f;
    s_modal_drain_ph = next;
    refreshPotModalValues();
}

static void onPotModalOk(lv_event_t * /*e*/) {
    PotState &p = g_state.pots[s_modal_pot_idx];
    if (s_modal_mode == 0) {
        if (s_modal_water_ml > 0) {
            p.water_ml = s_modal_water_ml;
            strncpy(p.water_date, "Heute", sizeof(p.water_date) - 1);
            p.water_date[sizeof(p.water_date) - 1] = '\0';

            // Optimistically start 30-Min-Untersetzer-Timer immediately
            g_state.saucer_active = true;
            g_state.saucer_done = false;
            g_state.saucer_pot = p.id;
            g_state.saucer_rem_s = SAUCER_TIMER_SEC;
            g_state.saucer_sync_ms = millis();
            g_state.dirty_timers = true;
            g_state.dirty_pots = true;

            MqttBridge::sendWater(p.id, s_modal_water_ml);
        }
    } else if (s_modal_mode == 1) {
        p.drain_ec = s_modal_drain_ec;
        p.drain_ph = s_modal_drain_ph;
        g_state.dirty_pots = true;
        MqttBridge::sendDrain(p.id, s_modal_drain_ec, s_modal_drain_ph);
    }
    lv_obj_add_flag(s_pot_modal, LV_OBJ_FLAG_HIDDEN);
}

// =============================================================================
// MarsPro Climate Thresholds & Targets Modal Logic
// =============================================================================
static lv_color_t metricColor(uint8_t metric);

static inline uintptr_t encodeLimitStep(uint8_t fieldId, int8_t delta) {
    return (uintptr_t)(((uint32_t)fieldId << 8) | (uint8_t)delta);
}

static void setClimateModalTab(uint8_t tab) {
    if (tab > 2) tab = 0;
    s_cm_tab = tab;
    lv_color_t activeCols[3] = {cLime(), cCyan(), cViolet()};
    for (uint8_t i = 0; i < 3; ++i) {
        lv_obj_t *lbl = lv_obj_get_child(s_cm_tab_btns[i], 0);
        if (i == tab) {
            lv_obj_clear_flag(s_cm_panels[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_bg_color(s_cm_tab_btns[i], activeCols[i], 0);
            lv_obj_set_style_border_color(s_cm_tab_btns[i], activeCols[i], 0);
            lv_obj_set_style_text_color(lbl, (i == 2) ? cText() : cBg(), 0);
        } else {
            lv_obj_add_flag(s_cm_panels[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_bg_color(s_cm_tab_btns[i], cCard(), 0);
            lv_obj_set_style_border_color(s_cm_tab_btns[i], cBorder(), 0);
            lv_obj_set_style_text_color(lbl, cDim(), 0);
        }
    }
}

static void refreshClimateModalValues() {
    char buf[64];
    const ClimateLimits &L = s_cm_draft;

    if (L.synced) {
        const char *phaseStr = L.day_target ? "Tag" : "Nacht";
        if (L.day_start[0] && L.day_end[0]) {
            snprintf(buf, sizeof(buf), "Aktiv: %s · Licht %s–%s", phaseStr, L.day_start, L.day_end);
        } else {
            snprintf(buf, sizeof(buf), "Aktiv: %s · MarsPro Sync", phaseStr);
        }
    } else {
        snprintf(buf, sizeof(buf), "Ziel- & Alarmwerte (Standard)");
    }
    lv_label_set_text(s_cm_lbl_sub, buf);

    // Panel 0: TEMP
    snprintf(buf, sizeof(buf), "%d °C", (int)L.temp_day);
    lv_label_set_text(s_cm_lbl_temp[0], buf);
    snprintf(buf, sizeof(buf), "%d °C", (int)L.temp_night);
    lv_label_set_text(s_cm_lbl_temp[1], buf);
    snprintf(buf, sizeof(buf), "+/-%d °C", (int)L.temp_deadband);
    lv_label_set_text(s_cm_lbl_temp[2], buf);
    snprintf(buf, sizeof(buf), "%d °C", (int)L.alarm_temp_min);
    lv_label_set_text(s_cm_lbl_temp[3], buf);
    snprintf(buf, sizeof(buf), "%d °C", (int)L.alarm_temp_max);
    lv_label_set_text(s_cm_lbl_temp[4], buf);

    // Panel 1: RLF
    snprintf(buf, sizeof(buf), "%d %%", (int)L.humi_day);
    lv_label_set_text(s_cm_lbl_humi[0], buf);
    snprintf(buf, sizeof(buf), "%d %%", (int)L.humi_night);
    lv_label_set_text(s_cm_lbl_humi[1], buf);
    snprintf(buf, sizeof(buf), "+/-%d %%", (int)L.humi_deadband);
    lv_label_set_text(s_cm_lbl_humi[2], buf);
    snprintf(buf, sizeof(buf), "%d %%", (int)L.alarm_humi_min);
    lv_label_set_text(s_cm_lbl_humi[3], buf);
    snprintf(buf, sizeof(buf), "%d %%", (int)L.alarm_humi_max);
    lv_label_set_text(s_cm_lbl_humi[4], buf);

    // Panel 2: VPD
    snprintf(buf, sizeof(buf), "%.1f kPa", L.alarm_vpd_min);
    lv_label_set_text(s_cm_lbl_vpd_min, buf);
    snprintf(buf, sizeof(buf), "%.1f kPa", L.alarm_vpd_max);
    lv_label_set_text(s_cm_lbl_vpd_max, buf);
}

static void openClimateModal(uint8_t tab) {
    s_cm_draft = g_state.limits;
    setClimateModalTab(tab);
    refreshClimateModalValues();
    lv_obj_clear_flag(s_climate_modal, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_climate_modal);
}

static void onKpiCardClick(lv_event_t *e) {
    uint8_t tab = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    openClimateModal(tab);
}

static void onOpenLimitsFromKlima(lv_event_t * /*e*/) {
    openClimateModal(s_chart_metric);
}

static void onClimateModalTab(lv_event_t *e) {
    uint8_t tab = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    setClimateModalTab(tab);
}

static void onClimateModalClose(lv_event_t * /*e*/) {
    lv_obj_add_flag(s_climate_modal, LV_OBJ_FLAG_HIDDEN);
}

static int8_t clampInt8(int v, int lo, int hi) {
    if (v < lo) return (int8_t)lo;
    if (v > hi) return (int8_t)hi;
    return (int8_t)v;
}

static void onClimateFieldStep(lv_event_t *e) {
    uintptr_t packed = (uintptr_t)lv_event_get_user_data(e);
    uint8_t fieldId = (uint8_t)(packed >> 8);
    int8_t delta = (int8_t)(packed & 0xFF);

    ClimateLimits &L = s_cm_draft;
    switch (fieldId) {
        case 0: L.temp_day = clampInt8((int)L.temp_day + delta, 10, 40); break;
        case 1: L.temp_night = clampInt8((int)L.temp_night + delta, 10, 40); break;
        case 2: L.temp_deadband = clampInt8((int)L.temp_deadband + delta, 1, 10); break;
        case 3:
            L.alarm_temp_min = clampInt8((int)L.alarm_temp_min + delta, 0, 50);
            if (L.alarm_temp_min > L.alarm_temp_max) L.alarm_temp_max = L.alarm_temp_min;
            break;
        case 4:
            L.alarm_temp_max = clampInt8((int)L.alarm_temp_max + delta, 0, 50);
            if (L.alarm_temp_max < L.alarm_temp_min) L.alarm_temp_min = L.alarm_temp_max;
            break;
        case 5: L.humi_day = clampInt8((int)L.humi_day + delta, 20, 95); break;
        case 6: L.humi_night = clampInt8((int)L.humi_night + delta, 20, 95); break;
        case 7: L.humi_deadband = clampInt8((int)L.humi_deadband + delta, 1, 20); break;
        case 8:
            L.alarm_humi_min = clampInt8((int)L.alarm_humi_min + delta, 0, 100);
            if (L.alarm_humi_min > L.alarm_humi_max) L.alarm_humi_max = L.alarm_humi_min;
            break;
        case 9:
            L.alarm_humi_max = clampInt8((int)L.alarm_humi_max + delta, 0, 100);
            if (L.alarm_humi_max < L.alarm_humi_min) L.alarm_humi_min = L.alarm_humi_max;
            break;
        case 10: {
            float next = roundf((L.alarm_vpd_min + delta * 0.1f) * 10.0f) / 10.0f;
            if (next < 0.0f) next = 0.0f;
            if (next > 3.0f) next = 3.0f;
            L.alarm_vpd_min = next;
            if (L.alarm_vpd_min > L.alarm_vpd_max) L.alarm_vpd_max = L.alarm_vpd_min;
            break;
        }
        case 11: {
            float next = roundf((L.alarm_vpd_max + delta * 0.1f) * 10.0f) / 10.0f;
            if (next < 0.0f) next = 0.0f;
            if (next > 3.0f) next = 3.0f;
            L.alarm_vpd_max = next;
            if (L.alarm_vpd_max < L.alarm_vpd_min) L.alarm_vpd_min = L.alarm_vpd_max;
            break;
        }
        default:
            return;
    }
    refreshClimateModalValues();
}

static void onClimateModalSave(lv_event_t * /*e*/) {
    g_state.limits = s_cm_draft;
    g_state.dirty_climate = true;
    g_state.dirty_history = true;
    MqttBridge::sendClimateLimits();
    lv_obj_add_flag(s_climate_modal, LV_OBJ_FLAG_HIDDEN);
}

// =============================================================================
// Klima Chart Callbacks (Good/Bad Zones + Day/Night Bands + Point Highlights)
// =============================================================================
static lv_color_t metricColor(uint8_t metric) {
    if (metric == 1) return cCyan();
    if (metric == 2) return cText();
    return cLime();
}

static void onChartDrawPartBegin(lv_event_t *e) {
    lv_obj_draw_part_dsc_t *dsc = lv_event_get_draw_part_dsc(e);
    if (!dsc) return;

    // Highlight individual data points outside the Soll corridor in warm orange
    if (dsc->part == LV_PART_ITEMS && dsc->type == LV_CHART_DRAW_PART_LINE_AND_POINT) {
        if (dsc->rect_dsc && dsc->value != LV_CHART_POINT_NONE) {
            bool outOfRange = (dsc->value < s_chart_good_min || dsc->value > s_chart_good_max);
            dsc->rect_dsc->bg_color = outOfRange ? cWarn() : metricColor(s_chart_metric);
        }
        return;
    }

    if (dsc->part != LV_PART_MAIN || dsc->type != LV_CHART_DRAW_PART_DIV_LINE_INIT) {
        return;
    }
    if (s_band_count == 0 || s_chart_y_max <= s_chart_y_min) return;

    lv_obj_t *chart = lv_event_get_target(e);
    lv_coord_t bw = lv_obj_get_style_border_width(chart, LV_PART_MAIN);
    lv_coord_t padL = lv_obj_get_style_pad_left(chart, LV_PART_MAIN) + bw;
    lv_coord_t padT = lv_obj_get_style_pad_top(chart, LV_PART_MAIN) + bw;
    lv_coord_t w = lv_obj_get_content_width(chart);
    lv_coord_t h = lv_obj_get_content_height(chart);
    if (w <= 0 || h <= 0) return;

    lv_coord_t x0 = chart->coords.x1 + padL;
    lv_coord_t y0 = chart->coords.y1 + padT;
    lv_coord_t yEnd = y0 + h - 1;

    // Compute exact pixel Y coordinates of Soll corridor matching lv_chart's own Y formula
    int32_t spanY = (int32_t)s_chart_y_max - (int32_t)s_chart_y_min;
    int32_t topOff = ((int32_t)(s_chart_good_max - s_chart_y_min) * h) / spanY;
    int32_t botOff = ((int32_t)(s_chart_good_min - s_chart_y_min) * h) / spanY;
    lv_coord_t yGoodTop = y0 + h - (lv_coord_t)topOff;
    lv_coord_t yGoodBot = y0 + h - (lv_coord_t)botOff;
    if (yGoodTop < y0) yGoodTop = y0;
    if (yGoodTop > yEnd) yGoodTop = yEnd;
    if (yGoodBot < yGoodTop) yGoodBot = yGoodTop;
    if (yGoodBot > yEnd) yGoodBot = yEnd;

    lv_draw_rect_dsc_t band_dsc;
    lv_draw_rect_dsc_init(&band_dsc);
    band_dsc.bg_opa = LV_OPA_COVER;
    band_dsc.border_width = 0;
    band_dsc.radius = 0;

    lv_draw_rect_dsc_t strip_dsc;
    lv_draw_rect_dsc_init(&strip_dsc);
    strip_dsc.bg_color = cLime();
    strip_dsc.bg_opa = LV_OPA_70;
    strip_dsc.border_width = 0;
    strip_dsc.radius = 0;

    for (uint8_t i = 0; i < s_band_count; ++i) {
        lv_coord_t bx1 = x0 + (lv_coord_t)(((int32_t)i * w) / s_band_count);
        lv_coord_t bx2 = x0 + (lv_coord_t)(((int32_t)(i + 1) * w) / s_band_count) - 1;
        if (bx2 < bx1) bx2 = bx1;

        bool isDaySlot = (s_band_day[i] != 0);

        // 1. Upper bad zone (> Soll-Max) in Blütenwerk Lila
        if (yGoodTop > y0) {
            band_dsc.bg_color = isDaySlot ? cBadDay() : cBadNight();
            lv_area_t topBad = {bx1, y0, bx2, (lv_coord_t)(yGoodTop - 1)};
            lv_draw_rect(dsc->draw_ctx, &band_dsc, &topBad);
        }

        // 2. Center good/Soll zone (Soll-Min .. Soll-Max) in Blütenwerk Green
        band_dsc.bg_color = isDaySlot ? cDayBand() : cNightBand();
        lv_area_t midGood = {bx1, yGoodTop, bx2, yGoodBot};
        lv_draw_rect(dsc->draw_ctx, &band_dsc, &midGood);

        // 3. Lower bad zone (< Soll-Min) in Blütenwerk Lila
        if (yGoodBot < yEnd) {
            band_dsc.bg_color = isDaySlot ? cBadDay() : cBadNight();
            lv_area_t botBad = {bx1, (lv_coord_t)(yGoodBot + 1), bx2, yEnd};
            lv_draw_rect(dsc->draw_ctx, &band_dsc, &botBad);
        }

        // Crisp 3px top lime bar marks 18h light phase without reusing purple
        if (isDaySlot) {
            lv_area_t topStrip = {bx1, y0, bx2, (lv_coord_t)(y0 + 2)};
            lv_draw_rect(dsc->draw_ctx, &strip_dsc, &topStrip);
        }
    }

    // Dashed purple threshold lines marking exact Soll-Max and Soll-Min boundaries
    lv_draw_line_dsc_t lim_dsc;
    lv_draw_line_dsc_init(&lim_dsc);
    lim_dsc.color = cViolet();
    lim_dsc.width = 2;
    lim_dsc.opa = LV_OPA_90;
    lim_dsc.dash_width = 6;
    lim_dsc.dash_gap = 4;

    if (yGoodTop > y0 && yGoodTop < yEnd) {
        lv_point_t p1 = {x0, yGoodTop};
        lv_point_t p2 = {(lv_coord_t)(x0 + w - 1), yGoodTop};
        lv_draw_line(dsc->draw_ctx, &lim_dsc, &p1, &p2);
    }
    if (yGoodBot > y0 && yGoodBot < yEnd) {
        lv_point_t p1 = {x0, yGoodBot};
        lv_point_t p2 = {(lv_coord_t)(x0 + w - 1), yGoodBot};
        lv_draw_line(dsc->draw_ctx, &lim_dsc, &p1, &p2);
    }

    // Crisp horizontal target line for active MarsPro Temp / RLF target
    if (s_chart_has_target && s_chart_target_val >= s_chart_y_min && s_chart_target_val <= s_chart_y_max) {
        int32_t tgtOff = ((int32_t)(s_chart_target_val - s_chart_y_min) * h) / spanY;
        lv_coord_t yTgt = y0 + h - (lv_coord_t)tgtOff;
        if (yTgt > y0 && yTgt < yEnd) {
            lv_draw_line_dsc_t tgt_dsc;
            lv_draw_line_dsc_init(&tgt_dsc);
            tgt_dsc.color = metricColor(s_chart_metric);
            tgt_dsc.width = 1;
            tgt_dsc.opa = LV_OPA_80;
            tgt_dsc.dash_width = 4;
            tgt_dsc.dash_gap = 4;
            lv_point_t p1 = {x0, yTgt};
            lv_point_t p2 = {(lv_coord_t)(x0 + w - 1), yTgt};
            lv_draw_line(dsc->draw_ctx, &tgt_dsc, &p1, &p2);
        }
    }
}

static void updateMetricButtons() {
    for (uint8_t i = 0; i < 3; ++i) {
        if (!s_btn_metric[i]) continue;
        bool act = (i == s_chart_metric);
        lv_color_t accent = metricColor(i);
        lv_obj_set_style_bg_color(s_btn_metric[i], act ? accent : cCard(), 0);
        lv_obj_set_style_border_color(s_btn_metric[i], act ? accent : cBorder(), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(s_btn_metric[i], 0), act ? cBg() : cDim(), 0);
    }
}

static void onChartMetricSelect(lv_event_t *e) {
    uint8_t m = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    if (m > 2) return;
    s_chart_metric = m;
    updateMetricButtons();
    g_state.dirty_climate = true;
    g_state.dirty_history = true;
}

static void onChartSpanToggle(lv_event_t *e) {
    bool use12h = ((uintptr_t)lv_event_get_user_data(e) != 0);
    s_chart_12h = use12h;

    lv_obj_set_style_bg_color(s_btn_24h, use12h ? cCard() : cCardAlt(), 0);
    lv_obj_set_style_border_color(s_btn_24h, use12h ? cBorder() : cText(), 0);
    lv_obj_set_style_border_width(s_btn_24h, use12h ? 1 : 2, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(s_btn_24h, 0), use12h ? cDim() : cText(), 0);

    lv_obj_set_style_bg_color(s_btn_12h, use12h ? cCardAlt() : cCard(), 0);
    lv_obj_set_style_border_color(s_btn_12h, use12h ? cText() : cBorder(), 0);
    lv_obj_set_style_border_width(s_btn_12h, use12h ? 2 : 1, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(s_btn_12h, 0), use12h ? cText() : cDim(), 0);

    g_state.dirty_history = true;
}

// =============================================================================
// Dünger Tab Callbacks
// =============================================================================
static void onMixWeekClick(lv_event_t *e) {
    uint8_t idx = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    if (idx > 2) return;
    g_state.mix_index = idx;
    g_state.feed_ec = NUTRIENT_MIXES[idx].target_ec;
    g_state.dirty_pots = true;
    refreshFertilizerCalc();
    MqttBridge::sendMixSelect(NUTRIENT_MIXES[idx].code);
}

static void onLitersAdd(lv_event_t *e) {
    int delta = (int)(intptr_t)lv_event_get_user_data(e);
    if (delta == 0) {
        g_state.mix_liters = 0;
    } else {
        uint32_t next = (uint32_t)g_state.mix_liters + (uint32_t)delta;
        g_state.mix_liters = (next > 200U) ? 200U : (uint16_t)next;
    }
    refreshFertilizerCalc();
}

static void onCanisterStart(lv_event_t * /*e*/) {
    g_state.canister_active = true;
    g_state.canister_expired = false;
    g_state.canister_rem_s = CANISTER_TIMER_SEC;
    g_state.canister_sync_ms = millis();
    g_state.dirty_timers = true;
    MqttBridge::sendCanisterStart(g_state.mix_liters, NUTRIENT_MIXES[g_state.mix_index].code);
}

static void onCanisterEmpty(lv_event_t * /*e*/) {
    g_state.canister_active = false;
    g_state.canister_expired = false;
    g_state.canister_rem_s = 0;
    g_state.dirty_timers = true;
    MqttBridge::sendCanisterEmpty();
}

static void onCalCardClick(lv_event_t *e) {
    s_cal_is_ph = ((uintptr_t)lv_event_get_user_data(e) == 0);
    if (s_cal_is_ph) {
        lv_label_set_text(s_cal_lbl_title, "pH-Stift kalibriert?");
        lv_label_set_text(s_cal_lbl_desc, "Setzt den 14-Tage-Countdown zurück\nund protokolliert im Grow-Tagebuch.");
    } else {
        lv_label_set_text(s_cal_lbl_title, "EC-Stift kalibriert?");
        lv_label_set_text(s_cal_lbl_desc, "Setzt den 30-Tage-Countdown zurück\nund protokolliert im Grow-Tagebuch.");
    }
    lv_obj_clear_flag(s_cal_modal, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_cal_modal);
}

static void onCalCancel(lv_event_t * /*e*/) {
    lv_obj_add_flag(s_cal_modal, LV_OBJ_FLAG_HIDDEN);
}

static void onCalConfirm(lv_event_t * /*e*/) {
    if (s_cal_is_ph) {
        g_state.ph_cal_days = PH_CAL_INTERVAL_D;
        MqttBridge::sendCalibrate("ph");
    } else {
        g_state.ec_cal_days = EC_CAL_INTERVAL_D;
        MqttBridge::sendCalibrate("ec");
    }
    g_state.dirty_timers = true;
    lv_obj_add_flag(s_cal_modal, LV_OBJ_FLAG_HIDDEN);
}

// =============================================================================
// UI Builders
// =============================================================================
static void buildTopBar(lv_obj_t *parent) {
    lv_obj_t *bar = lv_obj_create(parent);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_size(bar, SCREEN_WIDTH, 40);
    styleNoChrome(bar);

    // Tappable brand button (Blütenwerk Logo + Week badge)
    lv_obj_t *brand = lv_btn_create(bar);
    lv_obj_set_pos(brand, 6, 4);
    lv_obj_set_size(brand, 174, 32);
    lv_obj_set_style_bg_opa(brand, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_color(brand, cCard(), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(brand, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_set_style_radius(brand, 8, 0);
    lv_obj_set_style_border_width(brand, 0, 0);
    lv_obj_set_style_shadow_width(brand, 0, 0);
    lv_obj_set_style_pad_all(brand, 0, 0);
    lv_obj_add_event_cb(brand, onBrandClick, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *logo = lv_img_create(brand);
    lv_img_set_src(logo, &bw_logo_header);
    lv_obj_set_style_img_recolor(logo, cLime(), 0);
    lv_obj_set_style_img_recolor_opa(logo, LV_OPA_COVER, 0);
    lv_obj_align(logo, LV_ALIGN_LEFT_MID, 4, 0);

    s_lbl_week = lv_label_create(brand);
    lv_label_set_text(s_lbl_week, "BLÜTENWERK · W4");
    lv_obj_set_style_text_font(s_lbl_week, &bw_font_14, 0);
    lv_obj_set_style_text_color(s_lbl_week, cText(), 0);
    lv_obj_align(s_lbl_week, LV_ALIGN_LEFT_MID, 34, 0);

    // 30-Min-Untersetzer-Timer Pill (center-right, shown when active or done)
    s_btn_saucer_pill = lv_btn_create(bar);
    lv_obj_set_pos(s_btn_saucer_pill, 198, 5);
    lv_obj_set_size(s_btn_saucer_pill, 152, 30);
    lv_obj_set_style_bg_color(s_btn_saucer_pill, cCard(), 0);
    lv_obj_set_style_border_color(s_btn_saucer_pill, cLime(), 0);
    lv_obj_set_style_border_width(s_btn_saucer_pill, 2, 0);
    lv_obj_set_style_radius(s_btn_saucer_pill, 15, 0);
    lv_obj_set_style_shadow_width(s_btn_saucer_pill, 0, 0);
    lv_obj_set_style_pad_all(s_btn_saucer_pill, 0, 0);
    lv_obj_add_event_cb(s_btn_saucer_pill, onSaucerPillClick, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_flag(s_btn_saucer_pill, LV_OBJ_FLAG_HIDDEN);

    s_lbl_saucer_pill = lv_label_create(s_btn_saucer_pill);
    lv_label_set_text(s_lbl_saucer_pill, "P1 · 30:00");
    lv_obj_set_style_text_font(s_lbl_saucer_pill, &bw_font_14, 0);
    lv_obj_set_style_text_color(s_lbl_saucer_pill, cLime(), 0);
    lv_obj_center(s_lbl_saucer_pill);

    // Day/Night Phase Pill
    s_pill_phase = makeCard(bar, 366, 6, 82, 28, 14);
    s_lbl_phase = lv_label_create(s_pill_phase);
    lv_label_set_text(s_lbl_phase, "TAG");
    lv_obj_set_style_text_font(s_lbl_phase, &bw_font_14, 0);
    lv_obj_set_style_text_color(s_lbl_phase, cLime(), 0);
    lv_obj_center(s_lbl_phase);

    // Network status dot
    s_dot_net = lv_obj_create(bar);
    lv_obj_set_pos(s_dot_net, 456, 13);
    lv_obj_set_size(s_dot_net, 14, 14);
    lv_obj_set_style_radius(s_dot_net, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_dot_net, cWarn(), 0);
    lv_obj_set_style_bg_opa(s_dot_net, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_dot_net, 0, 0);
    lv_obj_clear_flag(s_dot_net, LV_OBJ_FLAG_SCROLLABLE);
}

static void buildBottomTabs(lv_obj_t *parent) {
    lv_obj_t *bar = lv_obj_create(parent);
    lv_obj_set_pos(bar, 0, 416);
    lv_obj_set_size(bar, SCREEN_WIDTH, 64);
    styleNoChrome(bar);

    const char *labels[3] = {"ZELT", "KLIMA", "DÜNGER"};
    for (uint8_t i = 0; i < 3; ++i) {
        lv_coord_t x = 7 + i * 156;
        s_tab_btns[i] = makeButton(
            bar, x, 6, 154, 52,
            labels[i], &bw_font_20,
            cCard(), cDim(), cBorder(), 1, 12
        );
        s_tab_lbls[i] = lv_obj_get_child(s_tab_btns[i], 0);
        lv_obj_add_event_cb(s_tab_btns[i], onTabClick, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    }
}

static void buildTabZelt(lv_obj_t *page) {
    // 1. Top KPI Row: TEMP · RLF · VPD (y=4..88) — tappable to edit MarsPro thresholds!
    const char *kpiTitles[3] = {"TEMP °C", "RLF %", "VPD kPa"};
    lv_obj_t **kpiTargets[3] = {&s_lbl_temp, &s_lbl_rh, &s_lbl_vpd};
    lv_color_t kpiColors[3] = {cText(), cText(), cLime()};

    for (uint8_t i = 0; i < 3; ++i) {
        lv_obj_t *card = lv_btn_create(page);
        lv_obj_set_pos(card, 7 + i * 158, 4);
        lv_obj_set_size(card, 150, 84);
        lv_obj_set_style_bg_color(card, cCard(), 0);
        lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(card, cCardAlt(), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(card, cBorder(), 0);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_set_style_radius(card, 12, 0);
        lv_obj_set_style_shadow_width(card, 0, 0);
        lv_obj_set_style_pad_all(card, 0, 0);
        lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(card, onKpiCardClick, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
        s_card_kpi[i] = card;

        lv_obj_t *lblTitle = lv_label_create(card);
        lv_label_set_text(lblTitle, kpiTitles[i]);
        lv_obj_set_style_text_font(lblTitle, &bw_font_14, 0);
        lv_obj_set_style_text_color(lblTitle, cDim(), 0);
        lv_obj_align(lblTitle, LV_ALIGN_TOP_MID, 0, 8);
        s_lbl_kpi_title[i] = lblTitle;

        lv_obj_t *lblVal = lv_label_create(card);
        lv_label_set_text(lblVal, "--");
        lv_obj_set_style_text_font(lblVal, &bw_font_36, 0);
        lv_obj_set_style_text_color(lblVal, kpiColors[i], 0);
        lv_obj_align(lblVal, LV_ALIGN_BOTTOM_MID, 0, -8);
        *kpiTargets[i] = lblVal;
    }

    // 2. Großes Zelt-Quadrat mit 6 großen Topf-Quadraten (y=96..372, h=276)
    lv_obj_t *tent = lv_obj_create(page);
    lv_obj_set_pos(tent, 7, 96);
    lv_obj_set_size(tent, 466, 276);
    lv_obj_set_style_bg_color(tent, cSurface(), 0);
    lv_obj_set_style_bg_opa(tent, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(tent, cBorder(), 0);
    lv_obj_set_style_border_width(tent, 2, 0);
    lv_obj_set_style_radius(tent, 14, 0);
    lv_obj_set_style_pad_all(tent, 0, 0);
    lv_obj_clear_flag(tent, LV_OBJ_FLAG_SCROLLABLE);

    // Strain legend bar inside tent frame
    s_lbl_legend_a = lv_label_create(tent);
    lv_label_set_text(s_lbl_legend_a, "• Sorte A");
    lv_label_set_long_mode(s_lbl_legend_a, LV_LABEL_LONG_DOT);
    lv_obj_set_width(s_lbl_legend_a, 218);
    lv_obj_set_style_text_font(s_lbl_legend_a, &bw_font_14, 0);
    lv_obj_set_style_text_color(s_lbl_legend_a, cLime(), 0);
    lv_obj_set_pos(s_lbl_legend_a, 12, 4);

    s_lbl_legend_b = lv_label_create(tent);
    lv_label_set_text(s_lbl_legend_b, "• Sorte B");
    lv_label_set_long_mode(s_lbl_legend_b, LV_LABEL_LONG_DOT);
    lv_obj_set_width(s_lbl_legend_b, 218);
    lv_obj_set_style_text_align(s_lbl_legend_b, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_font(s_lbl_legend_b, &bw_font_14, 0);
    lv_obj_set_style_text_color(s_lbl_legend_b, cViolet(), 0);
    lv_obj_align(s_lbl_legend_b, LV_ALIGN_TOP_RIGHT, -12, 4);

    // 6 Pot Squares (2 rows x 3 cols, 142x114px each)
    for (uint8_t i = 0; i < 6; ++i) {
        uint8_t row = i / 3;
        uint8_t col = i % 3;
        lv_coord_t px = 10 + col * 150;
        lv_coord_t py = 26 + row * 122;
        lv_color_t strainCol = strainColor(g_state.getPotStrainIdx(i));

        lv_obj_t *tile = lv_btn_create(tent);
        lv_obj_set_pos(tile, px, py);
        lv_obj_set_size(tile, 142, 114);
        lv_obj_set_style_bg_color(tile, cCard(), 0);
        lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(tile, cCardAlt(), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(tile, strainCol, 0);
        lv_obj_set_style_border_width(tile, 2, 0);
        lv_obj_set_style_radius(tile, 12, 0);
        lv_obj_set_style_shadow_width(tile, 0, 0);
        lv_obj_set_style_pad_all(tile, 0, 0);
        lv_obj_add_event_cb(tile, onPotTileClick, LV_EVENT_CLICKED, (void *)(uintptr_t)i);

        char idTxt[8];
        snprintf(idTxt, sizeof(idTxt), "P%u", i + 1);
        lv_obj_t *lblId = lv_label_create(tile);
        lv_label_set_text(lblId, idTxt);
        lv_label_set_long_mode(lblId, LV_LABEL_LONG_DOT);
        lv_obj_set_width(lblId, 124);
        lv_obj_set_style_text_font(lblId, &bw_font_16, 0);
        lv_obj_set_style_text_color(lblId, cText(), 0);
        lv_obj_align(lblId, LV_ALIGN_TOP_LEFT, 8, 4);

        lv_obj_t *lblBadge = lv_label_create(tile);
        lv_label_set_text(lblBadge, "");
        lv_obj_set_style_text_font(lblBadge, &bw_font_14, 0);
        lv_obj_set_style_text_color(lblBadge, cDim(), 0);
        lv_obj_align(lblBadge, LV_ALIGN_TOP_RIGHT, -8, 5);

        // Strain name label right under the plant name
        lv_obj_t *lblStrain = lv_label_create(tile);
        lv_label_set_text(lblStrain, g_state.getPotStrainName(i));
        lv_label_set_long_mode(lblStrain, LV_LABEL_LONG_DOT);
        lv_obj_set_width(lblStrain, 126);
        lv_obj_set_style_text_align(lblStrain, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(lblStrain, &bw_font_14, 0);
        lv_obj_set_style_text_color(lblStrain, strainCol, 0);
        lv_obj_align(lblStrain, LV_ALIGN_TOP_MID, 0, 24);

        // Centered flex row for big EC value + baseline-aligned unit (transparent to touch)
        lv_obj_t *ecRow = lv_obj_create(tile);
        styleNoChrome(ecRow);
        lv_obj_clear_flag(ecRow, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(ecRow, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(ecRow, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(ecRow, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(ecRow, 4, 0);
        lv_obj_align(ecRow, LV_ALIGN_TOP_MID, 0, 45);

        lv_obj_t *lblEc = lv_label_create(ecRow);
        lv_label_set_text(lblEc, "--");
        lv_obj_set_style_text_font(lblEc, &bw_font_28, 0);
        lv_obj_set_style_text_color(lblEc, cText(), 0);

        lv_obj_t *lblUnit = lv_label_create(ecRow);
        lv_label_set_text(lblUnit, "EC");
        lv_obj_set_style_text_font(lblUnit, &bw_font_14, 0);
        lv_obj_set_style_text_color(lblUnit, cDim(), 0);
        lv_obj_set_style_pad_bottom(lblUnit, 3, 0); // Match bw_font_28 baseline (7 - 4 = 3px)

        lv_obj_t *lblDate = lv_label_create(tile);
        lv_label_set_text(lblDate, "Geg.: --");
        lv_obj_set_style_text_font(lblDate, &bw_font_14, 0);
        lv_obj_set_style_text_color(lblDate, cDim(), 0);
        lv_obj_align(lblDate, LV_ALIGN_BOTTOM_MID, 0, -5);

        s_pot_tiles[i] = {tile, lblId, lblBadge, lblStrain, lblEc, lblUnit, lblDate};
    }
}

static void buildTabKlima(lv_obj_t *page) {
    // 1. Header: 3 Metric Switch Buttons (TEMP | RLF | VPD) + 24h/12h Toggle + LIMITS Popup Button (y=4..42)
    const char *mLabels[3] = {"TEMP", "RLF", "VPD"};
    for (uint8_t i = 0; i < 3; ++i) {
        s_btn_metric[i] = makeButton(
            page, 7 + i * 84, 4, 78, 38,
            mLabels[i], &bw_font_16,
            (i == 0) ? cLime() : cCard(),
            (i == 0) ? cBg() : cDim(),
            (i == 0) ? cLime() : cBorder(),
            1, 9
        );
        lv_obj_add_event_cb(s_btn_metric[i], onChartMetricSelect, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    }

    s_btn_24h = makeButton(page, 261, 4, 54, 38, "24h", &bw_font_14, cCardAlt(), cText(), cText(), 2, 9);
    lv_obj_add_event_cb(s_btn_24h, onChartSpanToggle, LV_EVENT_CLICKED, (void *)0);

    s_btn_12h = makeButton(page, 321, 4, 54, 38, "12h", &bw_font_14, cCard(), cDim(), cBorder(), 1, 9);
    lv_obj_add_event_cb(s_btn_12h, onChartSpanToggle, LV_EVENT_CLICKED, (void *)1);

    lv_obj_t *btnLimits = makeButton(page, 383, 4, 90, 38, "LIMITS", &bw_font_16, cCardAlt(), cLime(), cLime(), 2, 9);
    lv_obj_add_event_cb(btnLimits, onOpenLimitsFromKlima, LV_EVENT_CLICKED, nullptr);

    // 2. Chart Card with single-metric header, 5 Y-axis ticks, native lv_chart & 5 X-axis ticks (y=48..272, h=224)
    lv_obj_t *chartCard = makeCard(page, 7, 48, 466, 224, 12);

    s_lbl_chart_title = lv_label_create(chartCard);
    lv_label_set_text(s_lbl_chart_title, "TEMP  -- °C");
    lv_obj_set_style_text_font(s_lbl_chart_title, &bw_font_16, 0);
    lv_obj_set_style_text_color(s_lbl_chart_title, cLime(), 0);
    lv_obj_set_pos(s_lbl_chart_title, 12, 6);

    s_lbl_chart_minmax = lv_label_create(chartCard);
    lv_label_set_text(s_lbl_chart_minmax, "Soll 20–28°");
    lv_obj_set_style_text_font(s_lbl_chart_minmax, &bw_font_14, 0);
    lv_obj_set_style_text_color(s_lbl_chart_minmax, cDim(), 0);
    lv_obj_align(s_lbl_chart_minmax, LV_ALIGN_TOP_RIGHT, -12, 7);

    s_chart = lv_chart_create(chartCard);
    lv_obj_set_pos(s_chart, 54, 32);
    lv_obj_set_size(s_chart, 400, 162);
    lv_chart_set_type(s_chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(s_chart, 24);
    lv_chart_set_div_line_count(s_chart, 5, 5);
    lv_chart_set_range(s_chart, LV_CHART_AXIS_PRIMARY_Y, 160, 320);

    lv_obj_set_style_bg_color(s_chart, cNightBand(), 0);
    lv_obj_set_style_bg_opa(s_chart, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(s_chart, cBorder(), 0);
    lv_obj_set_style_border_width(s_chart, 1, 0);
    lv_obj_set_style_radius(s_chart, 6, 0);
    lv_obj_set_style_pad_all(s_chart, 6, 0);
    lv_obj_set_style_line_color(s_chart, cBorder(), LV_PART_MAIN);
    lv_obj_set_style_line_opa(s_chart, LV_OPA_60, LV_PART_MAIN);
    lv_obj_set_style_line_width(s_chart, 3, LV_PART_ITEMS);
    lv_obj_set_style_size(s_chart, 7, LV_PART_INDICATOR);
    lv_obj_set_style_radius(s_chart, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(s_chart, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_add_event_cb(s_chart, onChartDrawPartBegin, LV_EVENT_DRAW_PART_BEGIN, nullptr);

    // Single active series (switched cleanly between TEMP / RLF / VPD)
    s_ser_active = lv_chart_add_series(s_chart, cLime(), LV_CHART_AXIS_PRIMARY_Y);

    // 5 Y-axis tick labels aligned to the 5 horizontal grid lines (y=39, 76, 113, 150, 186)
    const lv_coord_t yTickPos[5] = {30, 67, 104, 141, 177};
    const char *yInit[5] = {"32°", "28°", "24°", "20°", "16°"};
    for (int i = 0; i < 5; ++i) {
        s_lbl_chart_y[i] = lv_label_create(chartCard);
        lv_label_set_text(s_lbl_chart_y[i], yInit[i]);
        lv_obj_set_style_text_font(s_lbl_chart_y[i], &bw_font_14, 0);
        lv_obj_set_style_text_color(s_lbl_chart_y[i], cText(), 0);
        lv_obj_set_width(s_lbl_chart_y[i], 46);
        lv_obj_set_style_text_align(s_lbl_chart_y[i], LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_pos(s_lbl_chart_y[i], 4, yTickPos[i]);
    }

    // 5 X-axis time labels aligned under the 5 vertical grid lines (x=61, 157, 254, 350, 447)
    const lv_coord_t xTickPos[5]   = {54, 131, 228, 324, 404};
    const lv_coord_t xTickW[5]     = {50, 52,  52,  52,  50};
    const lv_text_align_t xAln[5]  = {
        LV_TEXT_ALIGN_LEFT, LV_TEXT_ALIGN_CENTER, LV_TEXT_ALIGN_CENTER,
        LV_TEXT_ALIGN_CENTER, LV_TEXT_ALIGN_RIGHT
    };
    const char *xInit[5] = {"-24h", "-18h", "-12h", "-6h", "Jetzt"};
    for (int i = 0; i < 5; ++i) {
        s_lbl_chart_x[i] = lv_label_create(chartCard);
        lv_label_set_text(s_lbl_chart_x[i], xInit[i]);
        lv_obj_set_style_text_font(s_lbl_chart_x[i], &bw_font_14, 0);
        lv_obj_set_style_text_color(s_lbl_chart_x[i], cDim(), 0);
        lv_obj_set_width(s_lbl_chart_x[i], xTickW[i]);
        lv_obj_set_style_text_align(s_lbl_chart_x[i], xAln[i], 0);
        lv_obj_set_pos(s_lbl_chart_x[i], xTickPos[i], 198);
    }

    s_lbl_chart_empty = lv_label_create(chartCard);
    lv_label_set_text(s_lbl_chart_empty, "Warte auf 24h-Verlauf (HA)...");
    lv_obj_set_style_text_font(s_lbl_chart_empty, &bw_font_16, 0);
    lv_obj_set_style_text_color(s_lbl_chart_empty, cDim(), 0);
    lv_obj_align(s_lbl_chart_empty, LV_ALIGN_CENTER, 20, 4);

    // 3. Bottom Fan Cards: ABLUFT (%) & UMLUFT (%) (y=280..372, h=92)
    lv_obj_t *cardExh = makeCard(page, 7, 280, 228, 92, 12);
    lv_obj_t *lblExhT = lv_label_create(cardExh);
    lv_label_set_text(lblExhT, "ABLUFT");
    lv_obj_set_style_text_font(lblExhT, &bw_font_14, 0);
    lv_obj_set_style_text_color(lblExhT, cDim(), 0);
    lv_obj_set_pos(lblExhT, 14, 10);

    s_lbl_exhaust_val = lv_label_create(cardExh);
    lv_label_set_text(s_lbl_exhaust_val, "-- %");
    lv_obj_set_style_text_font(s_lbl_exhaust_val, &bw_font_36, 0);
    lv_obj_set_style_text_color(s_lbl_exhaust_val, cLime(), 0);
    lv_obj_align(s_lbl_exhaust_val, LV_ALIGN_TOP_RIGHT, -14, 14);

    s_bar_exhaust = lv_bar_create(cardExh);
    lv_obj_set_pos(s_bar_exhaust, 14, 66);
    lv_obj_set_size(s_bar_exhaust, 200, 14);
    lv_bar_set_range(s_bar_exhaust, 0, 100);
    lv_obj_set_style_bg_color(s_bar_exhaust, cBg(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_bar_exhaust, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(s_bar_exhaust, 7, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_bar_exhaust, cLime(), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(s_bar_exhaust, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(s_bar_exhaust, 7, LV_PART_INDICATOR);

    lv_obj_t *cardCirc = makeCard(page, 245, 280, 228, 92, 12);
    lv_obj_t *lblCircT = lv_label_create(cardCirc);
    lv_label_set_text(lblCircT, "UMLUFT");
    lv_obj_set_style_text_font(lblCircT, &bw_font_14, 0);
    lv_obj_set_style_text_color(lblCircT, cDim(), 0);
    lv_obj_set_pos(lblCircT, 14, 10);

    s_lbl_circ_val = lv_label_create(cardCirc);
    lv_label_set_text(s_lbl_circ_val, "-- %");
    lv_obj_set_style_text_font(s_lbl_circ_val, &bw_font_36, 0);
    lv_obj_set_style_text_color(s_lbl_circ_val, cViolet(), 0);
    lv_obj_align(s_lbl_circ_val, LV_ALIGN_TOP_RIGHT, -14, 14);

    s_bar_circ = lv_bar_create(cardCirc);
    lv_obj_set_pos(s_bar_circ, 14, 66);
    lv_obj_set_size(s_bar_circ, 200, 14);
    lv_bar_set_range(s_bar_circ, 0, 100);
    lv_obj_set_style_bg_color(s_bar_circ, cBg(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_bar_circ, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(s_bar_circ, 7, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_bar_circ, cViolet(), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(s_bar_circ, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(s_bar_circ, 7, LV_PART_INDICATOR);
}

static void buildTabDuenger(lv_obj_t *page) {
    // 1. 3 Wochen-Buttons: W1 / Spülen · Woche 2–3 · Woche 4+ (y=4..48)
    for (uint8_t i = 0; i < 3; ++i) {
        s_btn_week_mix[i] = makeButton(
            page, 7 + i * 158, 4, 150, 44,
            NUTRIENT_MIXES[i].label, &bw_font_16,
            cCard(), cDim(), cBorder(), 1, 10
        );
        lv_obj_add_event_cb(s_btn_week_mix[i], onMixWeekClick, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    }

    // 2. +1L / +2L / +5L + Summe + Reset 0 (y=54..104)
    const int addVals[3] = {1, 2, 5};
    const char *addLbls[3] = {"+1L", "+2L", "+5L"};
    for (int i = 0; i < 3; ++i) {
        lv_obj_t *b = makeButton(
            page, 7 + i * 82, 54, 76, 48,
            addLbls[i], &bw_font_20,
            cCardAlt(), cText(), cBorder(), 1, 10
        );
        lv_obj_add_event_cb(b, onLitersAdd, LV_EVENT_CLICKED, (void *)(intptr_t)addVals[i]);
    }

    lv_obj_t *sumBox = makeCard(page, 253, 54, 146, 48, 10);
    s_lbl_liters = lv_label_create(sumBox);
    lv_label_set_text(s_lbl_liters, "10 L");
    lv_obj_set_style_text_font(s_lbl_liters, &bw_font_28, 0);
    lv_obj_set_style_text_color(s_lbl_liters, cLime(), 0);
    lv_obj_center(s_lbl_liters);

    lv_obj_t *btnRst = makeButton(page, 405, 54, 68, 48, "0", &bw_font_20, cCard(), cWarn(), cWarn(), 2, 10);
    lv_obj_add_event_cb(btnRst, onLitersAdd, LV_EVENT_CLICKED, (void *)0);

    // 3. 3 große Ergebnis-Boxen: PRO CORE (g) · PRO GROW (g) · ZIEL-pH (5,8) (y=110..200)
    lv_obj_t *boxCore = makeCard(page, 7, 110, 150, 90, 12);
    lv_obj_t *tCore = lv_label_create(boxCore);
    lv_label_set_text(tCore, "PRO CORE");
    lv_obj_set_style_text_font(tCore, &bw_font_14, 0);
    lv_obj_set_style_text_color(tCore, cDim(), 0);
    lv_obj_align(tCore, LV_ALIGN_TOP_MID, 0, 8);
    s_lbl_core_g = lv_label_create(boxCore);
    lv_label_set_text(s_lbl_core_g, "5.55 g");
    lv_obj_set_style_text_font(s_lbl_core_g, &bw_font_28, 0);
    lv_obj_set_style_text_color(s_lbl_core_g, cLime(), 0);
    lv_obj_align(s_lbl_core_g, LV_ALIGN_CENTER, 0, 2);
    s_lbl_core_rate = lv_label_create(boxCore);
    lv_label_set_text(s_lbl_core_rate, "0.555 g/L");
    lv_obj_set_style_text_font(s_lbl_core_rate, &bw_font_14, 0);
    lv_obj_set_style_text_color(s_lbl_core_rate, cDim(), 0);
    lv_obj_align(s_lbl_core_rate, LV_ALIGN_BOTTOM_MID, 0, -6);

    lv_obj_t *boxGrow = makeCard(page, 165, 110, 150, 90, 12);
    lv_obj_t *tGrow = lv_label_create(boxGrow);
    lv_label_set_text(tGrow, "PRO GROW");
    lv_obj_set_style_text_font(tGrow, &bw_font_14, 0);
    lv_obj_set_style_text_color(tGrow, cDim(), 0);
    lv_obj_align(tGrow, LV_ALIGN_TOP_MID, 0, 8);
    s_lbl_grow_g = lv_label_create(boxGrow);
    lv_label_set_text(s_lbl_grow_g, "9.25 g");
    lv_obj_set_style_text_font(s_lbl_grow_g, &bw_font_28, 0);
    lv_obj_set_style_text_color(s_lbl_grow_g, cLime(), 0);
    lv_obj_align(s_lbl_grow_g, LV_ALIGN_CENTER, 0, 2);
    s_lbl_grow_rate = lv_label_create(boxGrow);
    lv_label_set_text(s_lbl_grow_rate, "0.925 g/L");
    lv_obj_set_style_text_font(s_lbl_grow_rate, &bw_font_14, 0);
    lv_obj_set_style_text_color(s_lbl_grow_rate, cDim(), 0);
    lv_obj_align(s_lbl_grow_rate, LV_ALIGN_BOTTOM_MID, 0, -6);

    lv_obj_t *boxPh = makeCard(page, 323, 110, 150, 90, 12);
    lv_obj_t *tPh = lv_label_create(boxPh);
    lv_label_set_text(tPh, "ZIEL-pH");
    lv_obj_set_style_text_font(tPh, &bw_font_14, 0);
    lv_obj_set_style_text_color(tPh, cDim(), 0);
    lv_obj_align(tPh, LV_ALIGN_TOP_MID, 0, 8);
    s_lbl_target_ph = lv_label_create(boxPh);
    lv_label_set_text(s_lbl_target_ph, "5.8");
    lv_obj_set_style_text_font(s_lbl_target_ph, &bw_font_28, 0);
    lv_obj_set_style_text_color(s_lbl_target_ph, cViolet(), 0);
    lv_obj_align(s_lbl_target_ph, LV_ALIGN_CENTER, 0, 2);
    s_lbl_target_ec = lv_label_create(boxPh);
    lv_label_set_text(s_lbl_target_ec, "EC 1.9 · 0.5");
    lv_obj_set_style_text_font(s_lbl_target_ec, &bw_font_14, 0);
    lv_obj_set_style_text_color(s_lbl_target_ec, cDim(), 0);
    lv_obj_align(s_lbl_target_ec, LV_ALIGN_BOTTOM_MID, 0, -6);

    // 4. Kanister 3-Tage-Countdown (72h): ANGESETZT + WEGGEKIPPT (y=208..290)
    s_card_canister = makeCard(page, 7, 208, 466, 82, 12);
    lv_obj_t *lblCanT = lv_label_create(s_card_canister);
    lv_label_set_text(lblCanT, "KANISTER (72h)");
    lv_obj_set_style_text_font(lblCanT, &bw_font_14, 0);
    lv_obj_set_style_text_color(lblCanT, cDim(), 0);
    lv_obj_set_pos(lblCanT, 12, 10);

    s_lbl_canister_val = lv_label_create(s_card_canister);
    lv_label_set_text(s_lbl_canister_val, "LEER");
    lv_obj_set_style_text_font(s_lbl_canister_val, &bw_font_28, 0);
    lv_obj_set_style_text_color(s_lbl_canister_val, cDim(), 0);
    lv_obj_set_pos(s_lbl_canister_val, 12, 34);

    lv_obj_t *btnAng = makeButton(
        s_card_canister, 186, 13, 134, 56,
        "ANGESETZT", &bw_font_16,
        cLime(), cBg(), cLime(), 1, 10
    );
    lv_obj_add_event_cb(btnAng, onCanisterStart, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *btnWeg = makeButton(
        s_card_canister, 326, 13, 130, 56,
        "WEGGEKIPPT", &bw_font_16,
        cCardAlt(), cWarn(), cWarn(), 2, 10
    );
    lv_obj_add_event_cb(btnWeg, onCanisterEmpty, LV_EVENT_CLICKED, nullptr);

    // 5. Kalibrier-Countdowns unten: pH-Stift (14d) & EC-Stift (30d) (y=298..372)
    s_card_ph_cal = lv_btn_create(page);
    lv_obj_set_pos(s_card_ph_cal, 7, 298);
    lv_obj_set_size(s_card_ph_cal, 228, 74);
    lv_obj_set_style_bg_color(s_card_ph_cal, cCard(), 0);
    lv_obj_set_style_bg_color(s_card_ph_cal, cCardAlt(), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(s_card_ph_cal, cBorder(), 0);
    lv_obj_set_style_border_width(s_card_ph_cal, 2, 0);
    lv_obj_set_style_radius(s_card_ph_cal, 12, 0);
    lv_obj_set_style_shadow_width(s_card_ph_cal, 0, 0);
    lv_obj_set_style_pad_all(s_card_ph_cal, 0, 0);
    lv_obj_add_event_cb(s_card_ph_cal, onCalCardClick, LV_EVENT_CLICKED, (void *)0);

    lv_obj_t *tPhCal = lv_label_create(s_card_ph_cal);
    lv_label_set_text(tPhCal, "pH-STIFT (14d)");
    lv_obj_set_style_text_font(tPhCal, &bw_font_14, 0);
    lv_obj_set_style_text_color(tPhCal, cDim(), 0);
    lv_obj_align(tPhCal, LV_ALIGN_TOP_MID, 0, 10);

    s_lbl_ph_cal = lv_label_create(s_card_ph_cal);
    lv_label_set_text(s_lbl_ph_cal, "14 Tage");
    lv_obj_set_style_text_font(s_lbl_ph_cal, &bw_font_20, 0);
    lv_obj_set_style_text_color(s_lbl_ph_cal, cLime(), 0);
    lv_obj_align(s_lbl_ph_cal, LV_ALIGN_BOTTOM_MID, 0, -12);

    s_card_ec_cal = lv_btn_create(page);
    lv_obj_set_pos(s_card_ec_cal, 245, 298);
    lv_obj_set_size(s_card_ec_cal, 228, 74);
    lv_obj_set_style_bg_color(s_card_ec_cal, cCard(), 0);
    lv_obj_set_style_bg_color(s_card_ec_cal, cCardAlt(), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(s_card_ec_cal, cBorder(), 0);
    lv_obj_set_style_border_width(s_card_ec_cal, 2, 0);
    lv_obj_set_style_radius(s_card_ec_cal, 12, 0);
    lv_obj_set_style_shadow_width(s_card_ec_cal, 0, 0);
    lv_obj_set_style_pad_all(s_card_ec_cal, 0, 0);
    lv_obj_add_event_cb(s_card_ec_cal, onCalCardClick, LV_EVENT_CLICKED, (void *)1);

    lv_obj_t *tEcCal = lv_label_create(s_card_ec_cal);
    lv_label_set_text(tEcCal, "EC-STIFT (30d)");
    lv_obj_set_style_text_font(tEcCal, &bw_font_14, 0);
    lv_obj_set_style_text_color(tEcCal, cDim(), 0);
    lv_obj_align(tEcCal, LV_ALIGN_TOP_MID, 0, 10);

    s_lbl_ec_cal = lv_label_create(s_card_ec_cal);
    lv_label_set_text(s_lbl_ec_cal, "30 Tage");
    lv_obj_set_style_text_font(s_lbl_ec_cal, &bw_font_20, 0);
    lv_obj_set_style_text_color(s_lbl_ec_cal, cLime(), 0);
    lv_obj_align(s_lbl_ec_cal, LV_ALIGN_BOTTOM_MID, 0, -12);
}

static void buildPotModal(lv_obj_t *parent) {
    // Full-screen dimmed backdrop
    s_pot_modal = lv_obj_create(parent);
    lv_obj_set_pos(s_pot_modal, 0, 0);
    lv_obj_set_size(s_pot_modal, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(s_pot_modal, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_pot_modal, LV_OPA_80, 0);
    lv_obj_set_style_border_width(s_pot_modal, 0, 0);
    lv_obj_set_style_radius(s_pot_modal, 0, 0);
    lv_obj_set_style_pad_all(s_pot_modal, 0, 0);
    lv_obj_clear_flag(s_pot_modal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_pot_modal, LV_OBJ_FLAG_HIDDEN);

    // Centered modal card (462x462)
    lv_obj_t *dlg = lv_obj_create(s_pot_modal);
    lv_obj_set_size(dlg, 462, 462);
    lv_obj_center(dlg);
    lv_obj_set_style_bg_color(dlg, cBg(), 0);
    lv_obj_set_style_bg_opa(dlg, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(dlg, cBorder(), 0);
    lv_obj_set_style_border_width(dlg, 2, 0);
    lv_obj_set_style_radius(dlg, 16, 0);
    lv_obj_set_style_pad_all(dlg, 0, 0);
    lv_obj_clear_flag(dlg, LV_OBJ_FLAG_SCROLLABLE);

    // Header (y=10..52)
    s_pm_badge_id = lv_obj_create(dlg);
    lv_obj_set_pos(s_pm_badge_id, 12, 10);
    lv_obj_set_size(s_pm_badge_id, 50, 42);
    lv_obj_set_style_bg_color(s_pm_badge_id, cLime(), 0);
    lv_obj_set_style_bg_opa(s_pm_badge_id, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_pm_badge_id, 0, 0);
    lv_obj_set_style_radius(s_pm_badge_id, 10, 0);
    lv_obj_set_style_pad_all(s_pm_badge_id, 0, 0);
    s_pm_lbl_id = lv_label_create(s_pm_badge_id);
    lv_label_set_text(s_pm_lbl_id, "P1");
    lv_obj_set_style_text_font(s_pm_lbl_id, &bw_font_20, 0);
    lv_obj_set_style_text_color(s_pm_lbl_id, cBg(), 0);
    lv_obj_center(s_pm_lbl_id);

    // Tappable Plant Name & Strain Header Button (opens SORTE selector tab)
    s_pm_btn_strain = lv_btn_create(dlg);
    lv_obj_set_pos(s_pm_btn_strain, 68, 10);
    lv_obj_set_size(s_pm_btn_strain, 320, 42);
    lv_obj_set_style_bg_color(s_pm_btn_strain, cCard(), 0);
    lv_obj_set_style_bg_opa(s_pm_btn_strain, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_pm_btn_strain, cCardAlt(), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(s_pm_btn_strain, cLime(), 0);
    lv_obj_set_style_border_width(s_pm_btn_strain, 1, 0);
    lv_obj_set_style_radius(s_pm_btn_strain, 10, 0);
    lv_obj_set_style_shadow_width(s_pm_btn_strain, 0, 0);
    lv_obj_set_style_pad_all(s_pm_btn_strain, 0, 0);
    lv_obj_add_event_cb(s_pm_btn_strain, onPotModalSwitchMode, LV_EVENT_CLICKED, (void *)2);

    s_pm_lbl_pot_name = lv_label_create(s_pm_btn_strain);
    lv_label_set_text(s_pm_lbl_pot_name, "");
    lv_label_set_long_mode(s_pm_lbl_pot_name, LV_LABEL_LONG_DOT);
    lv_obj_set_width(s_pm_lbl_pot_name, 224);
    lv_obj_set_style_text_font(s_pm_lbl_pot_name, &bw_font_16, 0);
    lv_obj_set_style_text_color(s_pm_lbl_pot_name, cText(), 0);
    lv_obj_align(s_pm_lbl_pot_name, LV_ALIGN_TOP_LEFT, 10, 2);
    lv_obj_add_flag(s_pm_lbl_pot_name, LV_OBJ_FLAG_HIDDEN);

    s_pm_lbl_strain = lv_label_create(s_pm_btn_strain);
    lv_label_set_text(s_pm_lbl_strain, "Sorte A");
    lv_label_set_long_mode(s_pm_lbl_strain, LV_LABEL_LONG_DOT);
    lv_obj_set_width(s_pm_lbl_strain, 224);
    lv_obj_set_style_text_font(s_pm_lbl_strain, &bw_font_16, 0);
    lv_obj_set_style_text_color(s_pm_lbl_strain, cLime(), 0);
    lv_obj_align(s_pm_lbl_strain, LV_ALIGN_LEFT_MID, 10, 0);

    lv_obj_t *lblChangeStrain = lv_label_create(s_pm_btn_strain);
    lv_label_set_text(lblChangeStrain, "SORTE >");
    lv_obj_set_style_text_font(lblChangeStrain, &bw_font_14, 0);
    lv_obj_set_style_text_color(lblChangeStrain, cDim(), 0);
    lv_obj_align(lblChangeStrain, LV_ALIGN_RIGHT_MID, -10, 0);

    lv_obj_t *btnClose = makeButton(dlg, 394, 10, 54, 42, "×", &bw_font_28, cCard(), cText(), cBorder(), 1, 10);
    lv_obj_add_event_cb(btnClose, onPotModalClose, LV_EVENT_CLICKED, nullptr);

    // Topped row (y=60..118)
    lv_obj_t *topCard = makeCard(dlg, 12, 60, 434, 58, 12);
    s_pm_lbl_topped = lv_label_create(topCard);
    lv_label_set_text(s_pm_lbl_topped, "Getoppt: Noch nie");
    lv_obj_set_style_text_font(s_pm_lbl_topped, &bw_font_16, 0);
    lv_obj_set_style_text_color(s_pm_lbl_topped, cText(), 0);
    lv_obj_align(s_pm_lbl_topped, LV_ALIGN_LEFT_MID, 14, 0);

    lv_obj_t *btnTop = makeButton(
        topCard, 278, 7, 146, 44,
        "GETOPPT", &bw_font_16,
        cCardAlt(), cLime(), cLime(), 2, 10
    );
    lv_obj_add_event_cb(btnTop, onPotModalTopped, LV_EVENT_CLICKED, nullptr);

    // Mode Switcher: WASSER / DRAIN / SORTE (y=126..172)
    s_pm_btn_water_tab = makeButton(dlg, 12, 126, 139, 46, "WASSER", &bw_font_16, cLime(), cBg(), cLime(), 1, 10);
    lv_obj_add_event_cb(s_pm_btn_water_tab, onPotModalSwitchMode, LV_EVENT_CLICKED, (void *)0);

    s_pm_btn_drain_tab = makeButton(dlg, 159, 126, 140, 46, "DRAIN", &bw_font_16, cCard(), cDim(), cBorder(), 1, 10);
    lv_obj_add_event_cb(s_pm_btn_drain_tab, onPotModalSwitchMode, LV_EVENT_CLICKED, (void *)1);

    s_pm_btn_strain_tab = makeButton(dlg, 307, 126, 139, 46, "SORTE", &bw_font_16, cCard(), cDim(), cBorder(), 1, 10);
    lv_obj_add_event_cb(s_pm_btn_strain_tab, onPotModalSwitchMode, LV_EVENT_CLICKED, (void *)2);

    // ---- Panel A: WASSER (y=180..394, h=214) ----
    s_pm_panel_water = lv_obj_create(dlg);
    lv_obj_set_pos(s_pm_panel_water, 12, 180);
    lv_obj_set_size(s_pm_panel_water, 434, 214);
    styleNoChrome(s_pm_panel_water);

    lv_obj_t *mlCard = makeCard(s_pm_panel_water, 0, 0, 344, 70, 12);
    s_pm_lbl_ml = lv_label_create(mlCard);
    lv_label_set_text(s_pm_lbl_ml, "0 ml");
    lv_obj_set_style_text_font(s_pm_lbl_ml, &bw_font_36, 0);
    lv_obj_set_style_text_color(s_pm_lbl_ml, cLime(), 0);
    lv_obj_align(s_pm_lbl_ml, LV_ALIGN_TOP_MID, 0, 4);

    s_pm_lbl_last_w = lv_label_create(mlCard);
    lv_label_set_text(s_pm_lbl_last_w, "Noch nicht gegossen");
    lv_obj_set_style_text_font(s_pm_lbl_last_w, &bw_font_14, 0);
    lv_obj_set_style_text_color(s_pm_lbl_last_w, cDim(), 0);
    lv_obj_align(s_pm_lbl_last_w, LV_ALIGN_BOTTOM_MID, 0, -5);

    lv_obj_t *btnMlZero = makeButton(s_pm_panel_water, 352, 0, 82, 70, "0", &bw_font_28, cCard(), cWarn(), cWarn(), 2, 12);
    lv_obj_add_event_cb(btnMlZero, onWaterAdd, LV_EVENT_CLICKED, (void *)0);

    // Row 1: +50 / +100 / +200
    const int row1Vals[3] = {50, 100, 200};
    const char *row1Lbls[3] = {"+50", "+100", "+200"};
    for (int i = 0; i < 3; ++i) {
        lv_obj_t *b = makeButton(
            s_pm_panel_water, i * 148, 82, 138, 60,
            row1Lbls[i], &bw_font_20,
            cCardAlt(), cText(), cBorder(), 1, 12
        );
        lv_obj_add_event_cb(b, onWaterAdd, LV_EVENT_CLICKED, (void *)(intptr_t)row1Vals[i]);
    }

    // Row 2: +250 / +500 ml
    lv_obj_t *b250 = makeButton(s_pm_panel_water, 0, 152, 212, 60, "+250 ml", &bw_font_20, cCardAlt(), cText(), cBorder(), 1, 12);
    lv_obj_add_event_cb(b250, onWaterAdd, LV_EVENT_CLICKED, (void *)250);

    lv_obj_t *b500 = makeButton(s_pm_panel_water, 222, 152, 212, 60, "+500 ml", &bw_font_20, cCardAlt(), cText(), cBorder(), 1, 12);
    lv_obj_add_event_cb(b500, onWaterAdd, LV_EVENT_CLICKED, (void *)500);

    // ---- Panel B: DRAIN (y=180..394, h=214) ----
    s_pm_panel_drain = lv_obj_create(dlg);
    lv_obj_set_pos(s_pm_panel_drain, 12, 180);
    lv_obj_set_size(s_pm_panel_drain, 434, 214);
    styleNoChrome(s_pm_panel_drain);
    lv_obj_add_flag(s_pm_panel_drain, LV_OBJ_FLAG_HIDDEN);

    // Drain-EC Box (y=0..102)
    lv_obj_t *ecBox = makeCard(s_pm_panel_drain, 0, 0, 434, 102, 12);
    lv_obj_t *lblEcT = lv_label_create(ecBox);
    lv_label_set_text(lblEcT, "DRAIN-EC");
    lv_obj_set_style_text_font(lblEcT, &bw_font_14, 0);
    lv_obj_set_style_text_color(lblEcT, cDim(), 0);
    lv_obj_set_pos(lblEcT, 12, 12);

    s_pm_lbl_ec = lv_label_create(ecBox);
    lv_label_set_text(s_pm_lbl_ec, "1.9 mS");
    lv_obj_set_style_text_font(s_pm_lbl_ec, &bw_font_28, 0);
    lv_obj_set_style_text_color(s_pm_lbl_ec, cViolet(), 0);
    lv_obj_set_pos(s_pm_lbl_ec, 102, 4);

    s_pm_lbl_ec_delta = lv_label_create(ecBox);
    lv_label_set_text(s_pm_lbl_ec_delta, "Δ +0.0");
    lv_obj_set_style_text_font(s_pm_lbl_ec_delta, &bw_font_14, 0);
    lv_obj_set_style_text_color(s_pm_lbl_ec_delta, cLime(), 0);
    lv_obj_align(s_pm_lbl_ec_delta, LV_ALIGN_TOP_RIGHT, -12, 12);

    const int steps[4] = {-5, -1, 1, 5};
    const char *stepLbls[4] = {"-0.5", "-0.1", "+0.1", "+0.5"};
    for (int i = 0; i < 4; ++i) {
        lv_obj_t *b = makeButton(
            ecBox, 10 + i * 105, 46, 98, 48,
            stepLbls[i], &bw_font_16,
            cCardAlt(), cText(), cBorder(), 1, 10
        );
        lv_obj_add_event_cb(b, onDrainEcStep, LV_EVENT_CLICKED, (void *)(intptr_t)steps[i]);
    }

    // Drain-pH Box (y=110..212)
    lv_obj_t *phBox = makeCard(s_pm_panel_drain, 0, 110, 434, 102, 12);
    lv_obj_t *lblPhT = lv_label_create(phBox);
    lv_label_set_text(lblPhT, "DRAIN-pH");
    lv_obj_set_style_text_font(lblPhT, &bw_font_14, 0);
    lv_obj_set_style_text_color(lblPhT, cDim(), 0);
    lv_obj_set_pos(lblPhT, 12, 12);

    s_pm_lbl_ph = lv_label_create(phBox);
    lv_label_set_text(s_pm_lbl_ph, "5.8");
    lv_obj_set_style_text_font(s_pm_lbl_ph, &bw_font_28, 0);
    lv_obj_set_style_text_color(s_pm_lbl_ph, cViolet(), 0);
    lv_obj_set_pos(s_pm_lbl_ph, 116, 4);

    s_pm_lbl_ph_status = lv_label_create(phBox);
    lv_label_set_text(s_pm_lbl_ph_status, "OK (Ziel 5.5–6.5)");
    lv_obj_set_style_text_font(s_pm_lbl_ph_status, &bw_font_14, 0);
    lv_obj_set_style_text_color(s_pm_lbl_ph_status, cLime(), 0);
    lv_obj_align(s_pm_lbl_ph_status, LV_ALIGN_TOP_RIGHT, -12, 12);

    for (int i = 0; i < 4; ++i) {
        lv_obj_t *b = makeButton(
            phBox, 10 + i * 105, 46, 98, 48,
            stepLbls[i], &bw_font_16,
            cCardAlt(), cText(), cBorder(), 1, 10
        );
        lv_obj_add_event_cb(b, onDrainPhStep, LV_EVENT_CLICKED, (void *)(intptr_t)steps[i]);
    }

    // ---- Panel C: SORTE (y=180..394, h=214) ----
    s_pm_panel_strain = lv_obj_create(dlg);
    lv_obj_set_pos(s_pm_panel_strain, 12, 180);
    lv_obj_set_size(s_pm_panel_strain, 434, 214);
    styleNoChrome(s_pm_panel_strain);
    lv_obj_add_flag(s_pm_panel_strain, LV_OBJ_FLAG_HIDDEN);

    for (uint8_t i = 0; i < MAX_STRAINS; ++i) {
        uint8_t col = i % 2;
        uint8_t row = i / 2;
        lv_obj_t *b = makeButton(
            s_pm_panel_strain,
            col * 222, row * 54, 212, 48,
            "", &bw_font_16,
            cCard(), cText(), strainColor(i), 2, 10
        );
        lv_obj_t *lbl = lv_obj_get_child(b, 0);
        lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
        lv_obj_set_width(lbl, 196);
        lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_add_event_cb(b, onPotModalStrainSelect, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
        lv_obj_add_flag(b, LV_OBJ_FLAG_HIDDEN);

        s_pm_strain_btns[i] = b;
        s_pm_strain_lbls[i] = lbl;
        s_pm_btn_strain_slot[i] = i;
    }

    s_pm_lbl_strain_hint = lv_label_create(s_pm_panel_strain);
    lv_label_set_text(s_pm_lbl_strain_hint, "Sorten bearbeiten: http://" MDNS_HOSTNAME ".local/plants");
    lv_obj_set_style_text_font(s_pm_lbl_strain_hint, &bw_font_14, 0);
    lv_obj_set_style_text_color(s_pm_lbl_strain_hint, cDim(), 0);
    lv_obj_align(s_pm_lbl_strain_hint, LV_ALIGN_BOTTOM_MID, 0, -4);

    // Footer: Fetter OK Button (y=402..452)
    s_pm_btn_ok = makeButton(dlg, 12, 400, 434, 50, "OK · SPEICHERN", &bw_font_20, cLime(), cBg(), cLime(), 1, 12);
    lv_obj_add_event_cb(s_pm_btn_ok, onPotModalOk, LV_EVENT_CLICKED, nullptr);
}

static void buildCalModal(lv_obj_t *parent) {
    s_cal_modal = lv_obj_create(parent);
    lv_obj_set_pos(s_cal_modal, 0, 0);
    lv_obj_set_size(s_cal_modal, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(s_cal_modal, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_cal_modal, LV_OPA_80, 0);
    lv_obj_set_style_border_width(s_cal_modal, 0, 0);
    lv_obj_set_style_pad_all(s_cal_modal, 0, 0);
    lv_obj_add_flag(s_cal_modal, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *dlg = lv_obj_create(s_cal_modal);
    lv_obj_set_size(dlg, 400, 224);
    lv_obj_center(dlg);
    lv_obj_set_style_bg_color(dlg, cBg(), 0);
    lv_obj_set_style_bg_opa(dlg, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(dlg, cLime(), 0);
    lv_obj_set_style_border_width(dlg, 2, 0);
    lv_obj_set_style_radius(dlg, 16, 0);
    lv_obj_set_style_pad_all(dlg, 0, 0);
    lv_obj_clear_flag(dlg, LV_OBJ_FLAG_SCROLLABLE);

    s_cal_lbl_title = lv_label_create(dlg);
    lv_label_set_text(s_cal_lbl_title, "Kalibriert?");
    lv_obj_set_style_text_font(s_cal_lbl_title, &bw_font_20, 0);
    lv_obj_set_style_text_color(s_cal_lbl_title, cLime(), 0);
    lv_obj_align(s_cal_lbl_title, LV_ALIGN_TOP_MID, 0, 20);

    s_cal_lbl_desc = lv_label_create(dlg);
    lv_label_set_text(s_cal_lbl_desc, "");
    lv_obj_set_style_text_font(s_cal_lbl_desc, &bw_font_14, 0);
    lv_obj_set_style_text_color(s_cal_lbl_desc, cText(), 0);
    lv_obj_set_style_text_align(s_cal_lbl_desc, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_cal_lbl_desc, LV_ALIGN_CENTER, 0, -8);

    lv_obj_t *btnNo = makeButton(dlg, 18, 150, 174, 54, "ABBRUCH", &bw_font_16, cCard(), cDim(), cBorder(), 1, 10);
    lv_obj_add_event_cb(btnNo, onCalCancel, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *btnYes = makeButton(dlg, 206, 150, 174, 54, "KALIBRIERT ✓", &bw_font_16, cLime(), cBg(), cLime(), 1, 10);
    lv_obj_add_event_cb(btnYes, onCalConfirm, LV_EVENT_CLICKED, nullptr);
}

static void buildInfoModal(lv_obj_t *parent) {
    s_info_modal = lv_obj_create(parent);
    lv_obj_set_pos(s_info_modal, 0, 0);
    lv_obj_set_size(s_info_modal, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(s_info_modal, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_info_modal, LV_OPA_80, 0);
    lv_obj_set_style_border_width(s_info_modal, 0, 0);
    lv_obj_set_style_pad_all(s_info_modal, 0, 0);
    lv_obj_add_flag(s_info_modal, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *dlg = lv_obj_create(s_info_modal);
    lv_obj_set_size(dlg, 420, 326);
    lv_obj_center(dlg);
    lv_obj_set_style_bg_color(dlg, cBg(), 0);
    lv_obj_set_style_bg_opa(dlg, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(dlg, cBorder(), 0);
    lv_obj_set_style_border_width(dlg, 2, 0);
    lv_obj_set_style_radius(dlg, 16, 0);
    lv_obj_set_style_pad_all(dlg, 0, 0);
    lv_obj_clear_flag(dlg, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *logo = lv_img_create(dlg);
    lv_img_set_src(logo, &bw_logo_header);
    lv_obj_set_style_img_recolor(logo, cLime(), 0);
    lv_obj_set_style_img_recolor_opa(logo, LV_OPA_COVER, 0);
    lv_obj_set_pos(logo, 18, 16);

    lv_obj_t *title = lv_label_create(dlg);
    lv_label_set_text(title, "BLÜTENWERK PANEL");
    lv_obj_set_style_text_font(title, &bw_font_20, 0);
    lv_obj_set_style_text_color(title, cLime(), 0);
    lv_obj_set_pos(title, 54, 18);

    s_info_lbl_body = lv_label_create(dlg);
    lv_label_set_text(s_info_lbl_body, "");
    lv_obj_set_style_text_font(s_info_lbl_body, &bw_font_14, 0);
    lv_obj_set_style_text_color(s_info_lbl_body, cText(), 0);
    lv_obj_set_style_text_line_space(s_info_lbl_body, 6, 0);
    lv_obj_set_pos(s_info_lbl_body, 18, 62);

    lv_obj_t *btnAp = makeButton(dlg, 18, 254, 186, 52, "SETUP-AP", &bw_font_16, cCardAlt(), cWarn(), cWarn(), 2, 10);
    lv_obj_add_event_cb(btnAp, onInfoStartAp, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *btnOk = makeButton(dlg, 214, 254, 186, 52, "SCHLIESSEN", &bw_font_16, cLime(), cBg(), cLime(), 1, 10);
    lv_obj_add_event_cb(btnOk, onInfoClose, LV_EVENT_CLICKED, nullptr);
}

static void addStepBtnEvents(lv_obj_t *btn, uintptr_t payload) {
    lv_obj_add_event_cb(btn, onClimateFieldStep, LV_EVENT_SHORT_CLICKED, (void *)payload);
    lv_obj_add_event_cb(btn, onClimateFieldStep, LV_EVENT_LONG_PRESSED, (void *)payload);
    lv_obj_add_event_cb(btn, onClimateFieldStep, LV_EVENT_LONG_PRESSED_REPEAT, (void *)payload);
}

static lv_obj_t *buildLimitRow(lv_obj_t *parent, lv_coord_t y, const char *title,
                               lv_color_t accent, uint8_t fieldId) {
    lv_obj_t *row = makeCard(parent, 0, y, 434, 52, 10);

    lv_obj_t *lblTitle = lv_label_create(row);
    lv_label_set_text(lblTitle, title);
    lv_obj_set_style_text_font(lblTitle, &bw_font_16, 0);
    lv_obj_set_style_text_color(lblTitle, (accent.full == cViolet().full) ? cViolet() : cText(), 0);
    lv_obj_align(lblTitle, LV_ALIGN_LEFT_MID, 12, 0);

    lv_obj_t *btnMin = makeButton(row, 188, 5, 68, 42, "-", &bw_font_28, cCardAlt(), cText(), cBorder(), 1, 10);
    addStepBtnEvents(btnMin, encodeLimitStep(fieldId, -1));

    lv_obj_t *lblVal = lv_label_create(row);
    lv_label_set_text(lblVal, "--");
    lv_obj_set_width(lblVal, 96);
    lv_obj_set_style_text_align(lblVal, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(lblVal, &bw_font_20, 0);
    lv_obj_set_style_text_color(lblVal, accent, 0);
    lv_obj_align(lblVal, LV_ALIGN_LEFT_MID, 258, 0);

    lv_obj_t *btnPlus = makeButton(row, 356, 5, 68, 42, "+", &bw_font_28, cCardAlt(), cText(), cBorder(), 1, 10);
    addStepBtnEvents(btnPlus, encodeLimitStep(fieldId, +1));

    return lblVal;
}

static void buildClimateModal(lv_obj_t *parent) {
    s_climate_modal = lv_obj_create(parent);
    lv_obj_set_pos(s_climate_modal, 0, 0);
    lv_obj_set_size(s_climate_modal, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(s_climate_modal, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_climate_modal, LV_OPA_80, 0);
    lv_obj_set_style_border_width(s_climate_modal, 0, 0);
    lv_obj_set_style_radius(s_climate_modal, 0, 0);
    lv_obj_set_style_pad_all(s_climate_modal, 0, 0);
    lv_obj_clear_flag(s_climate_modal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_climate_modal, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *dlg = lv_obj_create(s_climate_modal);
    lv_obj_set_size(dlg, 462, 462);
    lv_obj_center(dlg);
    lv_obj_set_style_bg_color(dlg, cBg(), 0);
    lv_obj_set_style_bg_opa(dlg, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(dlg, cBorder(), 0);
    lv_obj_set_style_border_width(dlg, 2, 0);
    lv_obj_set_style_radius(dlg, 16, 0);
    lv_obj_set_style_pad_all(dlg, 0, 0);
    lv_obj_clear_flag(dlg, LV_OBJ_FLAG_SCROLLABLE);

    // Header (y=10..52)
    lv_obj_t *title = lv_label_create(dlg);
    lv_label_set_text(title, "MARSPRO LIMITS");
    lv_obj_set_style_text_font(title, &bw_font_20, 0);
    lv_obj_set_style_text_color(title, cLime(), 0);
    lv_obj_set_pos(title, 14, 10);

    s_cm_lbl_sub = lv_label_create(dlg);
    lv_label_set_text(s_cm_lbl_sub, "Ziel- & Alarmwerte");
    lv_obj_set_style_text_font(s_cm_lbl_sub, &bw_font_14, 0);
    lv_obj_set_style_text_color(s_cm_lbl_sub, cDim(), 0);
    lv_obj_set_pos(s_cm_lbl_sub, 14, 34);

    lv_obj_t *btnClose = makeButton(dlg, 394, 10, 54, 42, "×", &bw_font_28, cCard(), cText(), cBorder(), 1, 10);
    lv_obj_add_event_cb(btnClose, onClimateModalClose, LV_EVENT_CLICKED, nullptr);

    // 3 Metric Tabs: TEMP | RLF | VPD (y=58..100)
    const char *tLbls[3] = {"TEMP", "RLF", "VPD"};
    const lv_coord_t tX[3] = {12, 159, 307};
    const lv_coord_t tW[3] = {139, 140, 139};
    for (uint8_t i = 0; i < 3; ++i) {
        s_cm_tab_btns[i] = makeButton(dlg, tX[i], 58, tW[i], 42, tLbls[i], &bw_font_16, cCard(), cDim(), cBorder(), 1, 10);
        lv_obj_add_event_cb(s_cm_tab_btns[i], onClimateModalTab, LV_EVENT_CLICKED, (void *)(uintptr_t)i);

        s_cm_panels[i] = lv_obj_create(dlg);
        lv_obj_set_pos(s_cm_panels[i], 12, 108);
        lv_obj_set_size(s_cm_panels[i], 434, 286);
        styleNoChrome(s_cm_panels[i]);
        lv_obj_add_flag(s_cm_panels[i], LV_OBJ_FLAG_HIDDEN);
    }

    // Panel 0: TEMP (5 rows: Tag, Nacht, Deadband, Alarm Min, Alarm Max)
    const char *tempRows[5] = {"ZIEL TAG", "ZIEL NACHT", "DEADBAND (+/-)", "ALARM MIN", "ALARM MAX"};
    for (uint8_t r = 0; r < 5; ++r) {
        lv_color_t acc = (r < 3) ? cLime() : cViolet();
        s_cm_lbl_temp[r] = buildLimitRow(s_cm_panels[0], r * 58, tempRows[r], acc, r);
    }

    // Panel 1: RLF (5 rows: Tag, Nacht, Deadband, Alarm Min, Alarm Max)
    for (uint8_t r = 0; r < 5; ++r) {
        lv_color_t acc = (r < 3) ? cCyan() : cViolet();
        s_cm_lbl_humi[r] = buildLimitRow(s_cm_panels[1], r * 58, tempRows[r], acc, (uint8_t)(5 + r));
    }

    // Panel 2: VPD (2 big cards: Alarm Min & Alarm Max with -0.5/-0.1/+0.1/+0.5)
    const int8_t vpdSteps[4] = {-5, -1, 1, 5};
    const char *vpdStepLbls[4] = {"-0.5", "-0.1", "+0.1", "+0.5"};
    const char *vpdTitles[2] = {"ALARM VPD MIN", "ALARM VPD MAX"};
    lv_obj_t **vpdTargets[2] = {&s_cm_lbl_vpd_min, &s_cm_lbl_vpd_max};

    for (uint8_t b = 0; b < 2; ++b) {
        lv_obj_t *box = makeCard(s_cm_panels[2], 0, 6 + b * 118, 434, 108, 12);
        lv_obj_t *lblT = lv_label_create(box);
        lv_label_set_text(lblT, vpdTitles[b]);
        lv_obj_set_style_text_font(lblT, &bw_font_14, 0);
        lv_obj_set_style_text_color(lblT, cDim(), 0);
        lv_obj_set_pos(lblT, 14, 14);

        lv_obj_t *lblV = lv_label_create(box);
        lv_label_set_text(lblV, "0.8 kPa");
        lv_obj_set_style_text_font(lblV, &bw_font_28, 0);
        lv_obj_set_style_text_color(lblV, cViolet(), 0);
        lv_obj_align(lblV, LV_ALIGN_TOP_RIGHT, -14, 6);
        *vpdTargets[b] = lblV;

        for (int i = 0; i < 4; ++i) {
            lv_obj_t *sb = makeButton(
                box, 10 + i * 105, 50, 98, 48,
                vpdStepLbls[i], &bw_font_16,
                cCardAlt(), cText(), cBorder(), 1, 10
            );
            addStepBtnEvents(sb, encodeLimitStep((uint8_t)(10 + b), vpdSteps[i]));
        }
    }

    lv_obj_t *vpdNote = lv_label_create(s_cm_panels[2]);
    lv_label_set_text(vpdNote, "MarsPro VPD-Alarmband (0.0 – 3.0 kPa)\nKein VPD-Zielwert – nur Alarm-Korridor");
    lv_obj_set_style_text_align(vpdNote, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(vpdNote, &bw_font_14, 0);
    lv_obj_set_style_text_color(vpdNote, cDim(), 0);
    lv_obj_align(vpdNote, LV_ALIGN_BOTTOM_MID, 0, -6);

    // Footer: Save to MarsPro button (y=400..450)
    s_cm_btn_save = makeButton(dlg, 12, 400, 434, 50, "SPEICHERN · MARSPRO", &bw_font_20, cLime(), cBg(), cLime(), 1, 12);
    lv_obj_add_event_cb(s_cm_btn_save, onClimateModalSave, LV_EVENT_CLICKED, nullptr);
}

// =============================================================================
// Data -> UI Refresh Functions
// =============================================================================
static void refreshChartHeader() {
    char buf[64];
    lv_color_t accent = metricColor(s_chart_metric);
    const ClimateLimits &L = g_state.limits;
    bool isBad = false;

    if (s_chart_metric == 0) {
        if (g_state.climate_valid) {
            if (g_state.temp_c > (float)L.alarm_temp_max) {
                isBad = true;
                snprintf(buf, sizeof(buf), "TEMP  %.1f °C  ZU WARM", g_state.temp_c);
            } else if (g_state.temp_c < (float)L.alarm_temp_min) {
                isBad = true;
                snprintf(buf, sizeof(buf), "TEMP  %.1f °C  ZU KALT", g_state.temp_c);
            } else {
                snprintf(buf, sizeof(buf), "TEMP  %.1f °C", g_state.temp_c);
            }
        } else {
            snprintf(buf, sizeof(buf), "TEMP  -- °C");
        }
    } else if (s_chart_metric == 1) {
        if (g_state.climate_valid) {
            if (g_state.humidity_pct > (float)L.alarm_humi_max) {
                isBad = true;
                snprintf(buf, sizeof(buf), "RLF  %.0f %%  ZU FEUCHT", g_state.humidity_pct);
            } else if (g_state.humidity_pct < (float)L.alarm_humi_min) {
                isBad = true;
                snprintf(buf, sizeof(buf), "RLF  %.0f %%  ZU TROCKEN", g_state.humidity_pct);
            } else {
                snprintf(buf, sizeof(buf), "RLF  %.0f %%", g_state.humidity_pct);
            }
        } else {
            snprintf(buf, sizeof(buf), "RLF  -- %%");
        }
    } else {
        if (g_state.climate_valid) {
            if (g_state.vpd_kpa > L.alarm_vpd_max + 0.005f) {
                isBad = true;
                snprintf(buf, sizeof(buf), "VPD  %.2f kPa  ZU HOCH", g_state.vpd_kpa);
            } else if (g_state.vpd_kpa < L.alarm_vpd_min - 0.005f) {
                isBad = true;
                snprintf(buf, sizeof(buf), "VPD  %.2f kPa  ZU TIEF", g_state.vpd_kpa);
            } else {
                snprintf(buf, sizeof(buf), "VPD  %.2f kPa", g_state.vpd_kpa);
            }
        } else {
            snprintf(buf, sizeof(buf), "VPD  -- kPa");
        }
    }

    lv_obj_set_style_text_color(s_lbl_chart_title, isBad ? cViolet() : accent, 0);
    lv_label_set_text(s_lbl_chart_title, buf);
}

static void refreshClimate() {
    char buf[64];
    const ClimateLimits &L = g_state.limits;

    snprintf(buf, sizeof(buf), "BLÜTENWERK · W%u", g_state.grow_week);
    lv_label_set_text(s_lbl_week, buf);

    // Show active MarsPro targets & VPD alarm band on ZELT KPI cards
    snprintf(buf, sizeof(buf), "TEMP · %d°", (int)g_state.activeTargetTemp());
    lv_label_set_text(s_lbl_kpi_title[0], buf);
    snprintf(buf, sizeof(buf), "RLF · %d%%", (int)g_state.activeTargetHumi());
    lv_label_set_text(s_lbl_kpi_title[1], buf);
    snprintf(buf, sizeof(buf), "VPD %.1f–%.1f", L.alarm_vpd_min, L.alarm_vpd_max);
    lv_label_set_text(s_lbl_kpi_title[2], buf);

    if (g_state.climate_valid) {
        bool tempAlarm = (g_state.temp_c < (float)L.alarm_temp_min || g_state.temp_c > (float)L.alarm_temp_max);
        bool rhAlarm   = (g_state.humidity_pct < (float)L.alarm_humi_min || g_state.humidity_pct > (float)L.alarm_humi_max);
        bool vpdAlarm  = (g_state.vpd_kpa < L.alarm_vpd_min - 0.005f || g_state.vpd_kpa > L.alarm_vpd_max + 0.005f);

        snprintf(buf, sizeof(buf), "%.1f°", g_state.temp_c);
        lv_label_set_text(s_lbl_temp, buf);
        lv_obj_set_style_text_color(s_lbl_temp, tempAlarm ? cWarn() : cText(), 0);
        lv_obj_set_style_border_color(s_card_kpi[0], tempAlarm ? cWarn() : cBorder(), 0);
        lv_obj_set_style_border_width(s_card_kpi[0], tempAlarm ? 2 : 1, 0);

        snprintf(buf, sizeof(buf), "%.0f%%", g_state.humidity_pct);
        lv_label_set_text(s_lbl_rh, buf);
        lv_obj_set_style_text_color(s_lbl_rh, rhAlarm ? cWarn() : cText(), 0);
        lv_obj_set_style_border_color(s_card_kpi[1], rhAlarm ? cWarn() : cBorder(), 0);
        lv_obj_set_style_border_width(s_card_kpi[1], rhAlarm ? 2 : 1, 0);

        snprintf(buf, sizeof(buf), "%.2f", g_state.vpd_kpa);
        lv_label_set_text(s_lbl_vpd, buf);
        lv_obj_set_style_text_color(s_lbl_vpd, vpdAlarm ? cWarn() : cLime(), 0);
        lv_obj_set_style_border_color(s_card_kpi[2], vpdAlarm ? cWarn() : cBorder(), 0);
        lv_obj_set_style_border_width(s_card_kpi[2], vpdAlarm ? 2 : 1, 0);

        snprintf(buf, sizeof(buf), "%u %%", g_state.exhaust_pct);
        lv_label_set_text(s_lbl_exhaust_val, buf);
        lv_bar_set_value(s_bar_exhaust, g_state.exhaust_pct, LV_ANIM_OFF);

        snprintf(buf, sizeof(buf), "%u %%", g_state.circ_pct);
        lv_label_set_text(s_lbl_circ_val, buf);
        lv_bar_set_value(s_bar_circ, g_state.circ_pct, LV_ANIM_OFF);
    }

    refreshChartHeader();

    // Day / Night phase badge
    if (g_state.is_day) {
        lv_label_set_text(s_lbl_phase, "TAG");
        lv_obj_set_style_text_color(s_lbl_phase, cLime(), 0);
        lv_obj_set_style_border_color(s_pill_phase, cLime(), 0);
    } else {
        lv_label_set_text(s_lbl_phase, "NACHT");
        lv_obj_set_style_text_color(s_lbl_phase, cViolet(), 0);
        lv_obj_set_style_border_color(s_pill_phase, cViolet(), 0);
    }
}

static void refreshHistory() {
    uint8_t total = g_state.history.count;
    uint8_t span = s_chart_12h ? 12 : 24;
    lv_color_t accent = metricColor(s_chart_metric);
    const ClimateLimits &L = g_state.limits;

    refreshChartHeader();
    lv_chart_set_series_color(s_chart, s_ser_active, accent);
    lv_chart_set_point_count(s_chart, span);
    s_band_count = span;

    // Update X-axis labels
    const char *x24[5] = {"-24h", "-18h", "-12h", "-6h", "Jetzt"};
    const char *x12[5] = {"-12h", "-9h", "-6h", "-3h", "Jetzt"};
    for (int i = 0; i < 5; ++i) {
        lv_label_set_text(s_lbl_chart_x[i], s_chart_12h ? x12[i] : x24[i]);
    }

    // Determine visible slice & min/max for Soll-oriented Y-axis scaling
    uint8_t copyCount = (total > span) ? span : total;
    uint8_t srcStart = (total > copyCount) ? (total - copyCount) : 0;
    uint8_t dstStart = span - copyCount;

    float minV = 1e9f;
    float maxV = -1e9f;
    for (uint8_t k = 0; k < copyCount; ++k) {
        uint8_t src = srcStart + k;
        float v = (s_chart_metric == 0) ? g_state.history.temp[src]
                : (s_chart_metric == 1) ? g_state.history.rh[src]
                                        : g_state.history.vpd[src];
        if (v < minV) minV = v;
        if (v > maxV) maxV = v;
    }

    // Configure Y-axis range & live MarsPro thresholds
    lv_coord_t yMin = 0;
    lv_coord_t yMax = 100;
    lv_coord_t goodMin = 0;
    lv_coord_t goodMax = 100;
    bool hasTarget = false;
    lv_coord_t targetVal = 0;
    char yBuf[16];
    char mmBuf[56];

    if (s_chart_metric == 0) {
        // TEMP (°C x10): uses live MarsPro alarm_temp_min..max & activeTargetTemp()
        goodMin = (lv_coord_t)(L.alarm_temp_min * 10);
        goodMax = (lv_coord_t)(L.alarm_temp_max * 10);
        hasTarget = true;
        targetVal = (lv_coord_t)(g_state.activeTargetTemp() * 10);

        float needLo = (copyCount > 0) ? fminf(minV, (float)L.alarm_temp_min) : (float)L.alarm_temp_min;
        float needHi = (copyCount > 0) ? fmaxf(maxV, (float)L.alarm_temp_max) : (float)L.alarm_temp_max;
        int lo = 16;
        int hi = 32;
        if (needLo < 12.0f || needHi > 36.0f) {
            lo = 8;
            hi = 40;
        } else if (needLo < 16.0f || needHi > 32.0f) {
            lo = 12;
            hi = 36;
        }
        if (needLo < (float)lo) lo = ((int)floorf(needLo / 4.0f) - 1) * 4;
        if (needHi > (float)hi) hi = ((int)ceilf(needHi / 4.0f) + 1) * 4;
        if (lo < 0) lo = 0;
        if (hi > 52) hi = 52;
        if (hi <= lo + 4) hi = lo + 16;

        yMin = (lv_coord_t)(lo * 10);
        yMax = (lv_coord_t)(hi * 10);
        for (int i = 0; i < 5; ++i) {
            int val = hi - ((hi - lo) * i) / 4;
            lv_coord_t tickScaled = (lv_coord_t)(val * 10);
            bool tickBad = (tickScaled < goodMin || tickScaled > goodMax);
            snprintf(yBuf, sizeof(yBuf), "%d°", val);
            lv_label_set_text(s_lbl_chart_y[i], yBuf);
            lv_obj_set_style_text_color(s_lbl_chart_y[i], tickBad ? cViolet() : cText(), 0);
        }
        snprintf(mmBuf, sizeof(mmBuf), "Ziel %d° (+/-%d) · %d–%d°",
                 (int)g_state.activeTargetTemp(), (int)L.temp_deadband,
                 (int)L.alarm_temp_min, (int)L.alarm_temp_max);
    } else if (s_chart_metric == 1) {
        // RLF (%): uses live MarsPro alarm_humi_min..max & activeTargetHumi()
        goodMin = (lv_coord_t)L.alarm_humi_min;
        goodMax = (lv_coord_t)L.alarm_humi_max;
        hasTarget = true;
        targetVal = (lv_coord_t)g_state.activeTargetHumi();

        float needLo = (copyCount > 0) ? fminf(minV, (float)L.alarm_humi_min) : (float)L.alarm_humi_min;
        float needHi = (copyCount > 0) ? fmaxf(maxV, (float)L.alarm_humi_max) : (float)L.alarm_humi_max;
        int lo = 40;
        int hi = 80;
        if (needLo < 20.0f) {
            lo = 0;
            hi = 100;
        } else if (needLo < 40.0f || needHi > 80.0f) {
            lo = 20;
            hi = 100;
        }
        yMin = (lv_coord_t)lo;
        yMax = (lv_coord_t)hi;
        for (int i = 0; i < 5; ++i) {
            int val = hi - ((hi - lo) * i) / 4;
            bool tickBad = (val < goodMin || val > goodMax);
            snprintf(yBuf, sizeof(yBuf), "%d%%", val);
            lv_label_set_text(s_lbl_chart_y[i], yBuf);
            lv_obj_set_style_text_color(s_lbl_chart_y[i], tickBad ? cViolet() : cText(), 0);
        }
        snprintf(mmBuf, sizeof(mmBuf), "Ziel %d%% (+/-%d) · %d–%d%%",
                 (int)g_state.activeTargetHumi(), (int)L.humi_deadband,
                 (int)L.alarm_humi_min, (int)L.alarm_humi_max);
    } else {
        // VPD (kPa x100): uses live MarsPro alarm_vpd_min..max
        goodMin = (lv_coord_t)roundf(L.alarm_vpd_min * 100.0f);
        goodMax = (lv_coord_t)roundf(L.alarm_vpd_max * 100.0f);
        hasTarget = false;

        float needLo = (copyCount > 0) ? fminf(minV, L.alarm_vpd_min) : L.alarm_vpd_min;
        float needHi = (copyCount > 0) ? fmaxf(maxV, L.alarm_vpd_max) : L.alarm_vpd_max;
        int loHund = 50;
        int hiHund = 170;
        if (needHi > 2.40f) {
            loHund = 0;
            hiHund = 320;
        } else if (needLo < 0.50f || needHi > 1.70f) {
            loHund = 0;
            hiHund = 240;
        }
        yMin = (lv_coord_t)loHund;
        yMax = (lv_coord_t)hiHund;
        for (int i = 0; i < 5; ++i) {
            int tickHund = hiHund - ((hiHund - loHund) * i) / 4;
            bool tickBad = (tickHund < goodMin || tickHund > goodMax);
            snprintf(yBuf, sizeof(yBuf), "%.1f", (float)tickHund / 100.0f);
            lv_label_set_text(s_lbl_chart_y[i], yBuf);
            lv_obj_set_style_text_color(s_lbl_chart_y[i], tickBad ? cViolet() : cText(), 0);
        }
        if (copyCount > 0) snprintf(mmBuf, sizeof(mmBuf), "Alarm %.1f–%.1f · %.2f–%.2f", L.alarm_vpd_min, L.alarm_vpd_max, minV, maxV);
        else snprintf(mmBuf, sizeof(mmBuf), "Alarm %.1f–%.1f kPa", L.alarm_vpd_min, L.alarm_vpd_max);
    }

    s_chart_y_min = yMin;
    s_chart_y_max = yMax;
    s_chart_good_min = goodMin;
    s_chart_good_max = goodMax;
    s_chart_has_target = hasTarget;
    s_chart_target_val = targetVal;

    lv_label_set_text(s_lbl_chart_minmax, mmBuf);
    lv_chart_set_range(s_chart, LV_CHART_AXIS_PRIMARY_Y, yMin, yMax);

    if (copyCount == 0) {
        lv_obj_clear_flag(s_lbl_chart_empty, LV_OBJ_FLAG_HIDDEN);
        for (uint8_t i = 0; i < span; ++i) {
            s_band_day[i] = g_state.is_day ? 1 : 0;
            lv_chart_set_value_by_id(s_chart, s_ser_active, i, LV_CHART_POINT_NONE);
        }
        lv_chart_refresh(s_chart);
        return;
    }

    lv_obj_add_flag(s_lbl_chart_empty, LV_OBJ_FLAG_HIDDEN);

    // Populate single active series (right-aligned to "Jetzt")
    for (uint8_t i = 0; i < span; ++i) {
        if (i < dstStart) {
            s_band_day[i] = g_state.history.day[srcStart];
            lv_chart_set_value_by_id(s_chart, s_ser_active, i, LV_CHART_POINT_NONE);
        } else {
            uint8_t src = srcStart + (i - dstStart);
            s_band_day[i] = g_state.history.day[src];

            int32_t scaled = 0;
            if (s_chart_metric == 0) {
                scaled = (int32_t)roundf(g_state.history.temp[src] * 10.0f);
            } else if (s_chart_metric == 1) {
                scaled = (int32_t)roundf(g_state.history.rh[src]);
            } else {
                scaled = (int32_t)roundf(g_state.history.vpd[src] * 100.0f);
            }
            lv_coord_t pt = (lv_coord_t)constrain(scaled, (int32_t)yMin, (int32_t)yMax);
            lv_chart_set_value_by_id(s_chart, s_ser_active, i, pt);
        }
    }
    lv_chart_refresh(s_chart);
}

static void refreshPots() {
    char buf[64];

    // Collect distinct strains currently assigned in the tent for the legend bar
    uint8_t usedStrains[6];
    uint8_t usedCount = 0;
    for (uint8_t i = 0; i < 6; ++i) {
        uint8_t si = g_state.getPotStrainIdx(i);
        bool exists = false;
        for (uint8_t k = 0; k < usedCount; ++k) {
            if (usedStrains[k] == si) { exists = true; break; }
        }
        if (!exists && usedCount < 6) {
            usedStrains[usedCount++] = si;
        }
    }

    if (usedCount >= 1) {
        snprintf(buf, sizeof(buf), "• %s", g_state.getStrainName(usedStrains[0]));
        lv_label_set_text(s_lbl_legend_a, buf);
        lv_obj_set_style_text_color(s_lbl_legend_a, strainColor(usedStrains[0]), 0);
    }
    if (usedCount == 2) {
        snprintf(buf, sizeof(buf), "• %s", g_state.getStrainName(usedStrains[1]));
        lv_label_set_text(s_lbl_legend_b, buf);
        lv_obj_set_style_text_color(s_lbl_legend_b, strainColor(usedStrains[1]), 0);
    } else if (usedCount > 2) {
        snprintf(buf, sizeof(buf), "%u Sorten · Topf tippen", (unsigned)usedCount);
        lv_label_set_text(s_lbl_legend_b, buf);
        lv_obj_set_style_text_color(s_lbl_legend_b, cDim(), 0);
    } else {
        lv_label_set_text(s_lbl_legend_b, "Tippen: Sorte & Gießen");
        lv_obj_set_style_text_color(s_lbl_legend_b, cDim(), 0);
    }

    for (uint8_t i = 0; i < 6; ++i) {
        const PotState &p = g_state.pots[i];
        PotTileWidgets &w = s_pot_tiles[i];
        uint8_t si = g_state.getPotStrainIdx(i);
        lv_color_t strainCol = strainColor(si);

        // Display custom plant name (or P1..P6)
        char dispName[PLANT_NAME_LEN];
        g_state.getPotDisplayName(i, dispName, sizeof(dispName));
        lv_label_set_text(w.lbl_id, dispName);
        lv_obj_set_style_text_color(w.lbl_id, cText(), 0);

        // Display assigned strain name in its color
        lv_label_set_text(w.lbl_strain, g_state.getStrainName(si));
        lv_obj_set_style_text_color(w.lbl_strain, strainCol, 0);

        bool saltAlarm = g_state.isPotSaltAlarm(i);
        bool phAlarm = g_state.isPotPhAlarm(i);
        bool anyAlarm = saltAlarm || phAlarm;

        if (anyAlarm) {
            lv_obj_set_style_border_color(w.card, cWarn(), 0);
            lv_obj_set_style_border_width(w.card, 3, 0);
        } else {
            lv_obj_set_style_border_color(w.card, strainCol, 0);
            lv_obj_set_style_border_width(w.card, 2, 0);
        }

        if (p.drain_ec > 0.01f) {
            snprintf(buf, sizeof(buf), "%.1f", p.drain_ec);
            lv_label_set_text(w.lbl_ec, buf);
            lv_obj_set_style_text_color(w.lbl_ec, saltAlarm ? cWarn() : cText(), 0);
            lv_label_set_text(w.lbl_unit, "mS");
            lv_obj_set_style_text_color(w.lbl_unit, saltAlarm ? cWarn() : cDim(), 0);
            lv_obj_clear_flag(w.lbl_unit, LV_OBJ_FLAG_HIDDEN);

            if (saltAlarm) {
                lv_label_set_text(w.lbl_badge, "SALZ!");
                lv_obj_set_style_text_color(w.lbl_badge, cWarn(), 0);
            } else if (phAlarm) {
                lv_label_set_text(w.lbl_badge, "pH!");
                lv_obj_set_style_text_color(w.lbl_badge, cWarn(), 0);
            } else {
                float delta = p.drain_ec - g_state.feed_ec;
                snprintf(buf, sizeof(buf), "Δ%+.1f", delta);
                lv_label_set_text(w.lbl_badge, buf);
                lv_obj_set_style_text_color(w.lbl_badge, (delta <= SALT_DELTA_IDEAL + 0.005f) ? cLime() : cDim(), 0);
            }
            lv_obj_set_width(w.lbl_id, 78);
        } else {
            lv_label_set_text(w.lbl_ec, "--");
            lv_obj_set_style_text_color(w.lbl_ec, cDim(), 0);
            lv_label_set_text(w.lbl_unit, "EC");
            lv_obj_set_style_text_color(w.lbl_unit, cDim(), 0);
            lv_obj_clear_flag(w.lbl_unit, LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(w.lbl_badge, "");
            lv_obj_set_width(w.lbl_id, 124);
        }

        if (p.water_date[0]) {
            if (p.water_ml > 0) {
                snprintf(buf, sizeof(buf), "%s · %uml", p.water_date, (unsigned)p.water_ml);
            } else {
                snprintf(buf, sizeof(buf), "Geg.: %s", p.water_date);
            }
            lv_label_set_text(w.lbl_date, buf);
            lv_obj_set_style_text_color(w.lbl_date, cCyan(), 0);
        } else {
            lv_label_set_text(w.lbl_date, "Geg.: --");
            lv_obj_set_style_text_color(w.lbl_date, cDim(), 0);
        }
    }
}

static void refreshFertilizerCalc() {
    uint8_t idx = (g_state.mix_index <= 2) ? g_state.mix_index : 2;
    const NutrientMix &mix = NUTRIENT_MIXES[idx];

    for (uint8_t i = 0; i < 3; ++i) {
        bool act = (i == idx);
        lv_obj_set_style_bg_color(s_btn_week_mix[i], act ? cLime() : cCard(), 0);
        lv_obj_set_style_border_color(s_btn_week_mix[i], act ? cLime() : cBorder(), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(s_btn_week_mix[i], 0), act ? cBg() : cDim(), 0);
    }

    char buf[32];
    snprintf(buf, sizeof(buf), "%u L", g_state.mix_liters);
    lv_label_set_text(s_lbl_liters, buf);

    float coreTotal = mix.core_g_per_l * (float)g_state.mix_liters;
    float growTotal = mix.grow_g_per_l * (float)g_state.mix_liters;

    snprintf(buf, sizeof(buf), "%.2f g", coreTotal);
    lv_label_set_text(s_lbl_core_g, buf);
    snprintf(buf, sizeof(buf), "%.3f g/L", mix.core_g_per_l);
    lv_label_set_text(s_lbl_core_rate, buf);

    snprintf(buf, sizeof(buf), "%.2f g", growTotal);
    lv_label_set_text(s_lbl_grow_g, buf);
    snprintf(buf, sizeof(buf), "%.3f g/L", mix.grow_g_per_l);
    lv_label_set_text(s_lbl_grow_rate, buf);

    snprintf(buf, sizeof(buf), "%.1f", TARGET_PH);
    lv_label_set_text(s_lbl_target_ph, buf);
    snprintf(buf, sizeof(buf), "EC %.1f · %.1f", mix.target_ec, WATER_BASE_EC);
    lv_label_set_text(s_lbl_target_ec, buf);
}

static void refreshTimers() {
    uint32_t now = millis();
    char buf[32];

    // 1. 30-Min-Untersetzer-Timer Pill in Top Bar
    if (g_state.saucer_active) {
        uint32_t rem = g_state.currentSaucerRemSec(now);
        if (rem == 0) {
            g_state.saucer_active = false;
            g_state.saucer_done = true;
        } else {
            uint32_t mm = rem / 60UL;
            uint32_t ss = rem % 60UL;
            snprintf(buf, sizeof(buf), "P%u · %02lu:%02lu", g_state.saucer_pot ? g_state.saucer_pot : 1, (unsigned long)mm, (unsigned long)ss);
            lv_label_set_text(s_lbl_saucer_pill, buf);
            lv_obj_set_style_bg_color(s_btn_saucer_pill, cCard(), 0);
            lv_obj_set_style_border_color(s_btn_saucer_pill, cLime(), 0);
            lv_obj_set_style_text_color(s_lbl_saucer_pill, cLime(), 0);
            lv_obj_clear_flag(s_btn_saucer_pill, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (!g_state.saucer_active) {
        if (g_state.saucer_done) {
            snprintf(buf, sizeof(buf), "P%u DRAIN!", g_state.saucer_pot ? g_state.saucer_pot : 1);
            lv_label_set_text(s_lbl_saucer_pill, buf);
            lv_obj_set_style_bg_color(s_btn_saucer_pill, cWarn(), 0);
            lv_obj_set_style_border_color(s_btn_saucer_pill, cWarn(), 0);
            lv_obj_set_style_text_color(s_lbl_saucer_pill, cBg(), 0);
            lv_obj_clear_flag(s_btn_saucer_pill, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(s_btn_saucer_pill, LV_OBJ_FLAG_HIDDEN);
        }
    }

    // 2. Kanister 72h Countdown
    if (g_state.canister_active) {
        uint32_t rem = g_state.currentCanisterRemSec(now);
        if (rem == 0) {
            g_state.canister_active = false;
            g_state.canister_expired = true;
        } else {
            uint32_t hrs = rem / 3600UL;
            uint32_t mins = (rem % 3600UL) / 60UL;
            snprintf(buf, sizeof(buf), "%luh %02lum", (unsigned long)hrs, (unsigned long)mins);
            lv_label_set_text(s_lbl_canister_val, buf);
            bool low = (hrs < 12UL);
            lv_obj_set_style_text_color(s_lbl_canister_val, low ? cWarn() : cLime(), 0);
            lv_obj_set_style_border_color(s_card_canister, low ? cWarn() : cBorder(), 0);
            lv_obj_set_style_border_width(s_card_canister, low ? 2 : 1, 0);
        }
    }
    if (!g_state.canister_active) {
        if (g_state.canister_expired) {
            lv_label_set_text(s_lbl_canister_val, "ABLAUF!");
            lv_obj_set_style_text_color(s_lbl_canister_val, cWarn(), 0);
            lv_obj_set_style_border_color(s_card_canister, cWarn(), 0);
            lv_obj_set_style_border_width(s_card_canister, 2, 0);
        } else {
            lv_label_set_text(s_lbl_canister_val, "LEER");
            lv_obj_set_style_text_color(s_lbl_canister_val, cDim(), 0);
            lv_obj_set_style_border_color(s_card_canister, cBorder(), 0);
            lv_obj_set_style_border_width(s_card_canister, 1, 0);
        }
    }

    // 3. pH-Stift (14d) & EC-Stift (30d) Calibration Cards
    if (g_state.ph_cal_days <= 0) {
        lv_label_set_text(s_lbl_ph_cal, "KALIBRIEREN!");
        lv_obj_set_style_text_color(s_lbl_ph_cal, cWarn(), 0);
        lv_obj_set_style_border_color(s_card_ph_cal, cWarn(), 0);
    } else {
        snprintf(buf, sizeof(buf), "%d Tage", (int)g_state.ph_cal_days);
        lv_label_set_text(s_lbl_ph_cal, buf);
        bool warnSoon = (g_state.ph_cal_days <= 2);
        lv_obj_set_style_text_color(s_lbl_ph_cal, warnSoon ? cWarn() : cLime(), 0);
        lv_obj_set_style_border_color(s_card_ph_cal, warnSoon ? cWarn() : cBorder(), 0);
    }

    if (g_state.ec_cal_days <= 0) {
        lv_label_set_text(s_lbl_ec_cal, "KALIBRIEREN!");
        lv_obj_set_style_text_color(s_lbl_ec_cal, cWarn(), 0);
        lv_obj_set_style_border_color(s_card_ec_cal, cWarn(), 0);
    } else {
        snprintf(buf, sizeof(buf), "%d Tage", (int)g_state.ec_cal_days);
        lv_label_set_text(s_lbl_ec_cal, buf);
        bool warnSoon = (g_state.ec_cal_days <= 3);
        lv_obj_set_style_text_color(s_lbl_ec_cal, warnSoon ? cWarn() : cLime(), 0);
        lv_obj_set_style_border_color(s_card_ec_cal, warnSoon ? cWarn() : cBorder(), 0);
    }

    refreshFertilizerCalc();
}

static void refreshNet() {
    if (g_state.wifi_connected && g_state.mqtt_connected) {
        lv_obj_set_style_bg_color(s_dot_net, cLime(), 0);
    } else if (g_state.wifi_connected) {
        lv_obj_set_style_bg_color(s_dot_net, cViolet(), 0);
    } else {
        lv_obj_set_style_bg_color(s_dot_net, cWarn(), 0);
    }
    if (s_info_modal && !lv_obj_has_flag(s_info_modal, LV_OBJ_FLAG_HIDDEN)) {
        updateInfoModalText();
    }
}

} // namespace

namespace UiManager {

void showBootSplash(const char *subtitle) {
    s_splash_scr = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(s_splash_scr, cBg(), 0);
    lv_obj_set_style_bg_opa(s_splash_scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_splash_scr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *logo = lv_img_create(s_splash_scr);
    lv_img_set_src(logo, &bw_logo_splash);
    lv_obj_set_style_img_recolor(logo, cLime(), 0);
    lv_obj_set_style_img_recolor_opa(logo, LV_OPA_COVER, 0);
    lv_obj_align(logo, LV_ALIGN_CENTER, 0, -54);

    lv_obj_t *title = lv_label_create(s_splash_scr);
    lv_label_set_text(title, "BLÜTENWERK MÜNSTER");
    lv_obj_set_style_text_font(title, &bw_font_20, 0);
    lv_obj_set_style_text_color(title, cText(), 0);
    lv_obj_align(title, LV_ALIGN_CENTER, 0, 36);

    s_splash_sub = lv_label_create(s_splash_scr);
    lv_label_set_text(s_splash_sub, subtitle ? subtitle : "Starte Panel...");
    lv_obj_set_style_text_font(s_splash_sub, &bw_font_14, 0);
    lv_obj_set_style_text_color(s_splash_sub, cDim(), 0);
    lv_obj_align(s_splash_sub, LV_ALIGN_CENTER, 0, 72);

    lv_scr_load(s_splash_scr);
    lv_timer_handler();
}

void updateBootSplash(const char *subtitle) {
    if (s_splash_sub && subtitle) {
        lv_label_set_text(s_splash_sub, subtitle);
        lv_timer_handler();
    }
}

void buildDashboard() {
    s_dash_scr = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(s_dash_scr, cBg(), 0);
    lv_obj_set_style_bg_opa(s_dash_scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_dash_scr, LV_OBJ_FLAG_SCROLLABLE);

    buildTopBar(s_dash_scr);

    // 3 Pre-built content pages (y=40..415, h=376)
    for (uint8_t i = 0; i < 3; ++i) {
        s_pages[i] = lv_obj_create(s_dash_scr);
        lv_obj_set_pos(s_pages[i], 0, 40);
        lv_obj_set_size(s_pages[i], SCREEN_WIDTH, 376);
        styleNoChrome(s_pages[i]);
    }

    buildTabZelt(s_pages[0]);
    buildTabKlima(s_pages[1]);
    buildTabDuenger(s_pages[2]);
    buildBottomTabs(s_dash_scr);

    buildPotModal(s_dash_scr);
    buildCalModal(s_dash_scr);
    buildInfoModal(s_dash_scr);
    buildClimateModal(s_dash_scr);

    selectTab(0);
    refreshClimate();
    refreshHistory();
    refreshPots();
    refreshTimers();
    refreshNet();

    lv_scr_load(s_dash_scr);
    if (s_splash_scr) {
        lv_obj_del(s_splash_scr);
        s_splash_scr = nullptr;
        s_splash_sub = nullptr;
    }
}

void showOtaOverlay(uint8_t pct, const char *status) {
    if (!s_ota_overlay) {
        s_ota_overlay = lv_obj_create(lv_layer_top());
        lv_obj_set_pos(s_ota_overlay, 0, 0);
        lv_obj_set_size(s_ota_overlay, SCREEN_WIDTH, SCREEN_HEIGHT);
        lv_obj_set_style_bg_color(s_ota_overlay, cBg(), 0);
        lv_obj_set_style_bg_opa(s_ota_overlay, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(s_ota_overlay, 0, 0);
        lv_obj_clear_flag(s_ota_overlay, LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t *logo = lv_img_create(s_ota_overlay);
        lv_img_set_src(logo, &bw_logo_splash);
        lv_obj_set_style_img_recolor(logo, cLime(), 0);
        lv_obj_set_style_img_recolor_opa(logo, LV_OPA_COVER, 0);
        lv_obj_align(logo, LV_ALIGN_CENTER, 0, -70);

        s_ota_lbl = lv_label_create(s_ota_overlay);
        lv_obj_set_style_text_font(s_ota_lbl, &bw_font_20, 0);
        lv_obj_set_style_text_color(s_ota_lbl, cText(), 0);
        lv_obj_align(s_ota_lbl, LV_ALIGN_CENTER, 0, 32);

        s_ota_bar = lv_bar_create(s_ota_overlay);
        lv_obj_set_size(s_ota_bar, 340, 22);
        lv_obj_align(s_ota_bar, LV_ALIGN_CENTER, 0, 80);
        lv_bar_set_range(s_ota_bar, 0, 100);
        lv_obj_set_style_bg_color(s_ota_bar, cCard(), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(s_ota_bar, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(s_ota_bar, 11, LV_PART_MAIN);
        lv_obj_set_style_bg_color(s_ota_bar, cLime(), LV_PART_INDICATOR);
        lv_obj_set_style_bg_opa(s_ota_bar, LV_OPA_COVER, LV_PART_INDICATOR);
        lv_obj_set_style_radius(s_ota_bar, 11, LV_PART_INDICATOR);
    }

    char buf[64];
    snprintf(buf, sizeof(buf), "%s (%u%%)", status ? status : "OTA", pct);
    lv_label_set_text(s_ota_lbl, buf);
    lv_bar_set_value(s_ota_bar, pct, LV_ANIM_OFF);
    lv_timer_handler();
}

void loop() {
    if (!s_dash_scr) {
        lv_timer_handler();
        return;
    }

    if (g_state.dirty_climate) {
        g_state.dirty_climate = false;
        refreshClimate();
    }
    if (g_state.dirty_history) {
        g_state.dirty_history = false;
        refreshHistory();
    }
    if (g_state.dirty_pots) {
        g_state.dirty_pots = false;
        refreshPots();
        if (s_pot_modal && !lv_obj_has_flag(s_pot_modal, LV_OBJ_FLAG_HIDDEN)) {
            refreshPotModalValues();
        }
    }
    if (g_state.dirty_timers) {
        g_state.dirty_timers = false;
        refreshTimers();
    }
    if (g_state.dirty_net) {
        g_state.dirty_net = false;
        refreshNet();
    }

    // Tick active countdown timers smoothly every 1000ms
    uint32_t now = millis();
    if ((g_state.saucer_active || g_state.canister_active) && (now - s_last_timer_tick_ms) >= 1000UL) {
        s_last_timer_tick_ms = now;
        refreshTimers();
    }

    lv_timer_handler();
}

} // namespace UiManager
