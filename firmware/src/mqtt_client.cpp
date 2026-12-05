#include "mqtt_client.h"
#include "config.h"
#include "app_state.h"

#include <Arduino.h>
#include <math.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

namespace {

WiFiClient s_wifi_client;
PubSubClient s_mqtt(s_wifi_client);
uint32_t s_last_reconnect_ms = 0;

static String makeTopic(const char *suffix) {
    String t(g_net_cfg.mqtt_prefix[0] ? g_net_cfg.mqtt_prefix : "growzelt");
    t += "/";
    t += suffix;
    return t;
}

static uint8_t mixCodeToIndex(const char *code) {
    if (!code || !code[0]) return 2;
    if (code[0] == 'A' || code[0] == 'a') return 0;
    if (code[0] == 'B' || code[0] == 'b') return 1;
    return 2;
}

static void parseClimate(JsonDocument &doc) {
    bool validFlag = !doc["valid"].is<int>() || (doc["valid"].as<int>() != 0);
    bool hasT = doc["temp"].is<float>() || doc["temp"].is<double>() || doc["temp"].is<int>();
    bool hasH = doc["rh"].is<float>() || doc["rh"].is<double>() || doc["rh"].is<int>();
    float t = hasT ? doc["temp"].as<float>() : 0.0f;
    float h = hasH ? doc["rh"].as<float>() : 0.0f;

    // Ignore HA float(0) fallback frames (0.0°C & 0% RH when MarsPro is unavailable/booting)
    if (validFlag && hasT && hasH && !(t == 0.0f && h == 0.0f)) {
        g_state.climate_valid = true;
        g_state.temp_c = t;
        g_state.humidity_pct = h;
        if (doc["vpd"].is<float>() || doc["vpd"].is<double>() || doc["vpd"].is<int>()) {
            g_state.vpd_kpa = doc["vpd"].as<float>();
        }
    }
    if (doc["day"].is<int>()) {
        g_state.is_day = (doc["day"].as<int>() != 0);
    } else if (doc["day"].is<bool>()) {
        g_state.is_day = doc["day"].as<bool>();
    }
    if (doc["light"].is<int>()) {
        g_state.light_on = (doc["light"].as<int>() != 0);
    }
    g_state.exhaust_pct = (uint8_t)constrain((int)(doc["exhaust"] | g_state.exhaust_pct), 0, 100);
    g_state.circ_pct = (uint8_t)constrain((int)(doc["circ"] | g_state.circ_pct), 0, 100);
    if (doc["week"].is<int>()) {
        g_state.grow_week = (uint8_t)constrain(doc["week"].as<int>(), 1, 20);
    }
    g_state.dirty_climate = true;
}

static void parseHistory(JsonDocument &doc) {
    JsonArray tArr = doc["t"].as<JsonArray>();
    JsonArray hArr = doc["h"].as<JsonArray>();
    JsonArray vArr = doc["v"].as<JsonArray>();
    JsonArray dArr = doc["d"].as<JsonArray>();
    if (tArr.isNull()) return;

    size_t n = tArr.size();
    if (n > 24) n = 24;
    size_t startIdx = (tArr.size() > 24) ? (tArr.size() - 24) : 0;

    g_state.history.count = (uint8_t)n;
    for (size_t i = 0; i < n; ++i) {
        size_t src = startIdx + i;
        g_state.history.temp[i] = tArr[src] | 24.0f;
        g_state.history.rh[i] = (!hArr.isNull() && src < hArr.size()) ? (hArr[src] | 55.0f) : 55.0f;
        g_state.history.vpd[i] = (!vArr.isNull() && src < vArr.size()) ? (vArr[src] | 1.1f) : 1.1f;
        g_state.history.day[i] = (!dArr.isNull() && src < dArr.size()) ? (uint8_t)((int)(dArr[src] | 1) ? 1 : 0) : 1;
    }
    g_state.dirty_history = true;
}

static void parsePots(JsonDocument &doc) {
    // Only apply legacy strain_a / strain_b from HA if the user has not saved custom strains locally on the panel
    if (!g_state.plants_local_saved) {
        if (doc["strain_a"].is<const char *>()) {
            const char *sa = doc["strain_a"].as<const char *>();
            if (sa && sa[0]) {
                strncpy(g_state.strains[0], sa, STRAIN_NAME_LEN - 1);
                g_state.strains[0][STRAIN_NAME_LEN - 1] = '\0';
            }
        }
        if (doc["strain_b"].is<const char *>()) {
            const char *sb = doc["strain_b"].as<const char *>();
            if (sb && sb[0]) {
                strncpy(g_state.strains[1], sb, STRAIN_NAME_LEN - 1);
                g_state.strains[1][STRAIN_NAME_LEN - 1] = '\0';
            }
        }
        g_state.syncLegacyStrains();
    }

    JsonArray pots = doc["pots"].as<JsonArray>();
    if (!pots.isNull()) {
        for (JsonObject p : pots) {
            int id = p["id"] | 0;
            if (id < 1 || id > 6) continue;
            PotState &ps = g_state.pots[id - 1];
            ps.id = (uint8_t)id;

            const char *wd = p["w_date"] | "";
            strncpy(ps.water_date, wd, sizeof(ps.water_date) - 1);
            ps.water_date[sizeof(ps.water_date) - 1] = '\0';

            ps.water_ml = (uint16_t)(p["w_ml"] | 0);
            ps.drain_ec = p["ec"] | 0.0f;
            ps.drain_ph = p["ph"] | 0.0f;

            const char *td = p["top"] | "";
            strncpy(ps.topped_date, td, sizeof(ps.topped_date) - 1);
            ps.topped_date[sizeof(ps.topped_date) - 1] = '\0';

            if (!g_state.plants_local_saved) {
                if (p["name"].is<const char *>()) {
                    const char *nm = p["name"].as<const char *>();
                    strncpy(ps.name, nm ? nm : "", PLANT_NAME_LEN - 1);
                    ps.name[PLANT_NAME_LEN - 1] = '\0';
                }
                if (p["strain_idx"].is<int>()) {
                    int si = p["strain_idx"].as<int>();
                    if (si >= 0 && si < MAX_STRAINS) {
                        ps.strain_idx = (uint8_t)si;
                    }
                }
            }
        }
    }
    g_state.dirty_pots = true;
}

static void parseTimers(JsonDocument &doc) {
    uint32_t now = millis();
    if (doc["week"].is<int>()) {
        g_state.grow_week = (uint8_t)constrain(doc["week"].as<int>(), 1, 20);
    }
    if (doc["mix"].is<const char *>()) {
        g_state.mix_index = mixCodeToIndex(doc["mix"].as<const char *>());
        g_state.feed_ec = NUTRIENT_MIXES[g_state.mix_index].target_ec;
    }
    if (doc["feed_ec"].is<float>() || doc["feed_ec"].is<double>()) {
        float fe = doc["feed_ec"].as<float>();
        if (fe > 0.2f) g_state.feed_ec = fe;
    }

    g_state.saucer_active = ((doc["saucer_active"] | 0) != 0);
    g_state.saucer_done = ((doc["saucer_done"] | 0) != 0);
    g_state.saucer_pot = (uint8_t)(doc["saucer_pot"] | 0);
    g_state.saucer_rem_s = (uint32_t)(doc["saucer_rem_s"] | 0);
    g_state.saucer_sync_ms = now;

    g_state.canister_active = ((doc["canister_active"] | 0) != 0);
    g_state.canister_expired = ((doc["canister_expired"] | 0) != 0);
    g_state.canister_rem_s = (uint32_t)(doc["canister_rem_s"] | 0);
    g_state.canister_sync_ms = now;

    g_state.ph_cal_days = (int16_t)(doc["ph_cal_days"] | PH_CAL_INTERVAL_D);
    g_state.ec_cal_days = (int16_t)(doc["ec_cal_days"] | EC_CAL_INTERVAL_D);

    g_state.dirty_timers = true;
    g_state.dirty_pots = true; // feed_ec affects salt buildup alarm border
    g_state.dirty_climate = true; // week label in top bar
}

static void parseLimits(JsonDocument &doc) {
    ClimateLimits &L = g_state.limits;
    bool valid = ((doc["valid"] | 1) != 0);
    if (!valid) return;

    L.synced = true;
    if (doc["day_target"].is<int>()) {
        L.day_target = (doc["day_target"].as<int>() != 0);
    } else if (doc["day_target"].is<bool>()) {
        L.day_target = doc["day_target"].as<bool>();
    }
    if (doc["t_day"].is<int>() || doc["t_day"].is<float>()) {
        L.temp_day = (int8_t)constrain((int)lroundf(doc["t_day"].as<float>()), 10, 40);
    }
    if (doc["t_night"].is<int>() || doc["t_night"].is<float>()) {
        L.temp_night = (int8_t)constrain((int)lroundf(doc["t_night"].as<float>()), 10, 40);
    }
    if (doc["t_band"].is<int>() || doc["t_band"].is<float>()) {
        L.temp_deadband = (int8_t)constrain((int)lroundf(doc["t_band"].as<float>()), 1, 10);
    }
    if (doc["h_day"].is<int>() || doc["h_day"].is<float>()) {
        L.humi_day = (int8_t)constrain((int)lroundf(doc["h_day"].as<float>()), 20, 95);
    }
    if (doc["h_night"].is<int>() || doc["h_night"].is<float>()) {
        L.humi_night = (int8_t)constrain((int)lroundf(doc["h_night"].as<float>()), 20, 95);
    }
    if (doc["h_band"].is<int>() || doc["h_band"].is<float>()) {
        L.humi_deadband = (int8_t)constrain((int)lroundf(doc["h_band"].as<float>()), 1, 20);
    }
    if (doc["t_min"].is<int>() || doc["t_min"].is<float>()) {
        L.alarm_temp_min = (int8_t)constrain((int)lroundf(doc["t_min"].as<float>()), 0, 50);
    }
    if (doc["t_max"].is<int>() || doc["t_max"].is<float>()) {
        L.alarm_temp_max = (int8_t)constrain((int)lroundf(doc["t_max"].as<float>()), 0, 50);
    }
    if (doc["h_min"].is<int>() || doc["h_min"].is<float>()) {
        L.alarm_humi_min = (int8_t)constrain((int)lroundf(doc["h_min"].as<float>()), 0, 100);
    }
    if (doc["h_max"].is<int>() || doc["h_max"].is<float>()) {
        L.alarm_humi_max = (int8_t)constrain((int)lroundf(doc["h_max"].as<float>()), 0, 100);
    }
    if (doc["v_min"].is<float>() || doc["v_min"].is<double>() || doc["v_min"].is<int>()) {
        float v = roundf(doc["v_min"].as<float>() * 10.0f) / 10.0f;
        L.alarm_vpd_min = constrain(v, 0.0f, 3.0f);
    }
    if (doc["v_max"].is<float>() || doc["v_max"].is<double>() || doc["v_max"].is<int>()) {
        float v = roundf(doc["v_max"].as<float>() * 10.0f) / 10.0f;
        L.alarm_vpd_max = constrain(v, 0.0f, 3.0f);
    }
    if (doc["day_start"].is<const char *>()) {
        strncpy(L.day_start, doc["day_start"].as<const char *>(), sizeof(L.day_start) - 1);
        L.day_start[sizeof(L.day_start) - 1] = '\0';
    }
    if (doc["day_end"].is<const char *>()) {
        strncpy(L.day_end, doc["day_end"].as<const char *>(), sizeof(L.day_end) - 1);
        L.day_end[sizeof(L.day_end) - 1] = '\0';
    }

    g_state.dirty_climate = true;
    g_state.dirty_history = true;
}

static void onMqttMessage(char *topic, byte *payload, unsigned int length) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, payload, length);
    if (err) {
        Serial.printf("[MQTT] JSON error on %s: %s\n", topic, err.c_str());
        return;
    }

    String t(topic);
    if (t.endsWith("/state/climate")) {
        parseClimate(doc);
    } else if (t.endsWith("/state/history")) {
        parseHistory(doc);
    } else if (t.endsWith("/state/pots")) {
        parsePots(doc);
    } else if (t.endsWith("/state/timers")) {
        parseTimers(doc);
    } else if (t.endsWith("/state/limits")) {
        parseLimits(doc);
    }
}

static bool publishCmd(const char *cmd, const char *jsonPayload) {
    if (!s_mqtt.connected()) return false;
    String topic = makeTopic((String("cmd/") + cmd).c_str());
    return s_mqtt.publish(topic.c_str(), jsonPayload, false);
}

static void attemptConnect() {
    if (!g_state.wifi_connected || g_net_cfg.mqtt_host[0] == '\0') return;

    s_mqtt.setServer(g_net_cfg.mqtt_host, g_net_cfg.mqtt_port ? g_net_cfg.mqtt_port : 1883);
    String clientId = "grow-panel-gemini-" + String((uint32_t)(ESP.getEfuseMac() & 0xFFFFFF), HEX);
    String lwtTopic = makeTopic("panel/status");

    bool ok = false;
    if (g_net_cfg.mqtt_user[0] != '\0') {
        ok = s_mqtt.connect(
            clientId.c_str(),
            g_net_cfg.mqtt_user,
            g_net_cfg.mqtt_pass,
            lwtTopic.c_str(), 0, true, "offline"
        );
    } else {
        ok = s_mqtt.connect(
            clientId.c_str(),
            lwtTopic.c_str(), 0, true, "offline"
        );
    }

    if (ok) {
        Serial.printf("[MQTT] Connected to %s:%u\n", g_net_cfg.mqtt_host, g_net_cfg.mqtt_port);
        g_state.mqtt_connected = true;
        g_state.dirty_net = true;

        s_mqtt.publish(lwtTopic.c_str(), "online", true);
        String subTopic = makeTopic("state/#");
        s_mqtt.subscribe(subTopic.c_str());
        MqttBridge::sendSyncRequest();
        if (g_state.plants_local_saved) {
            MqttBridge::sendPlantsConfig();
        }
    } else {
        Serial.printf("[MQTT] Connect failed rc=%d\n", s_mqtt.state());
        if (g_state.mqtt_connected) {
            g_state.mqtt_connected = false;
            g_state.dirty_net = true;
        }
    }
}

} // namespace

namespace MqttBridge {

void begin() {
    s_mqtt.setBufferSize(2048);
    s_mqtt.setKeepAlive(30);
    s_mqtt.setSocketTimeout(2);
    s_mqtt.setCallback(onMqttMessage);
}

void loop() {
    if (!g_state.wifi_connected || g_state.ota_in_progress || g_net_cfg.mqtt_host[0] == '\0') {
        if (g_state.mqtt_connected) {
            g_state.mqtt_connected = false;
            g_state.dirty_net = true;
        }
        return;
    }

    if (s_mqtt.connected()) {
        s_mqtt.loop();
    } else {
        if (g_state.mqtt_connected) {
            g_state.mqtt_connected = false;
            g_state.dirty_net = true;
        }
        uint32_t now = millis();
        if ((now - s_last_reconnect_ms) >= 5000UL) {
            s_last_reconnect_ms = now;
            attemptConnect();
        }
    }
}

void reconnectNow() {
    s_last_reconnect_ms = 0;
}

void sendWater(uint8_t pot, uint16_t ml) {
    char buf[64];
    snprintf(buf, sizeof(buf), "{\"pot\":%u,\"ml\":%u}", pot, ml);
    publishCmd("water", buf);
}

void sendDrain(uint8_t pot, float ec, float ph) {
    char buf[80];
    snprintf(buf, sizeof(buf), "{\"pot\":%u,\"ec\":%.2f,\"ph\":%.2f}", pot, ec, ph);
    publishCmd("drain", buf);
}

void sendTopped(uint8_t pot) {
    char buf[40];
    snprintf(buf, sizeof(buf), "{\"pot\":%u}", pot);
    publishCmd("top", buf);
}

void sendCanisterStart(uint16_t liters, char mixCode) {
    char buf[80];
    snprintf(buf, sizeof(buf), "{\"action\":\"start\",\"liters\":%u,\"mix\":\"%c\"}", liters, mixCode);
    publishCmd("canister", buf);
}

void sendCanisterEmpty() {
    publishCmd("canister", "{\"action\":\"empty\"}");
}

void sendSaucerAck() {
    publishCmd("saucer", "{\"action\":\"ack\"}");
}

void sendCalibrate(const char *pen) {
    char buf[48];
    snprintf(buf, sizeof(buf), "{\"pen\":\"%s\"}", pen);
    publishCmd("calibrate", buf);
}

void sendMixSelect(char mixCode) {
    char buf[32];
    snprintf(buf, sizeof(buf), "{\"mix\":\"%c\"}", mixCode);
    publishCmd("mix", buf);
}

void sendPlantsConfig() {
    if (!s_mqtt.connected()) return;
    JsonDocument doc;
    JsonArray sArr = doc["strains"].to<JsonArray>();
    for (uint8_t i = 0; i < MAX_STRAINS; ++i) {
        if (g_state.strains[i][0] != '\0') {
            sArr.add(g_state.strains[i]);
        }
    }
    JsonArray pArr = doc["pots"].to<JsonArray>();
    for (uint8_t i = 0; i < 6; ++i) {
        JsonObject po = pArr.add<JsonObject>();
        po["id"] = g_state.pots[i].id;
        po["name"] = g_state.pots[i].name;
        uint8_t si = g_state.getPotStrainIdx(i);
        po["strain_idx"] = si;
        po["strain"] = g_state.getStrainName(si);
    }
    String payload;
    serializeJson(doc, payload);
    publishCmd("plants", payload.c_str());
}

void sendPotStrain(uint8_t pot, uint8_t strainIdx, const char *strainName, const char *potName) {
    if (!s_mqtt.connected()) return;
    JsonDocument doc;
    doc["pot"] = pot;
    doc["strain_idx"] = strainIdx;
    doc["strain"] = strainName ? strainName : "";
    doc["name"] = potName ? potName : "";
    String payload;
    serializeJson(doc, payload);
    publishCmd("pot_strain", payload.c_str());
}

void sendClimateLimits() {
    if (!s_mqtt.connected()) return;
    const ClimateLimits &L = g_state.limits;
    JsonDocument doc;
    doc["t_day"]   = (int)L.temp_day;
    doc["t_night"] = (int)L.temp_night;
    doc["t_band"]  = (int)L.temp_deadband;
    doc["h_day"]   = (int)L.humi_day;
    doc["h_night"] = (int)L.humi_night;
    doc["h_band"]  = (int)L.humi_deadband;
    doc["t_min"]   = (int)L.alarm_temp_min;
    doc["t_max"]   = (int)L.alarm_temp_max;
    doc["h_min"]   = (int)L.alarm_humi_min;
    doc["h_max"]   = (int)L.alarm_humi_max;
    doc["v_min"]   = roundf(L.alarm_vpd_min * 10.0f) / 10.0f;
    doc["v_max"]   = roundf(L.alarm_vpd_max * 10.0f) / 10.0f;
    String payload;
    serializeJson(doc, payload);
    publishCmd("limits", payload.c_str());
}

void sendSyncRequest() {
    publishCmd("sync", "{}");
}

} // namespace MqttBridge
