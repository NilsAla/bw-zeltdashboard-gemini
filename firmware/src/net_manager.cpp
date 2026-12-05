#include "net_manager.h"
#include "config.h"
#include "app_state.h"
#include "ui_manager.h"
#include "display_hal.h"
#include "bw_logo_web.h"

#include <Arduino.h>
#include <WiFi.h>
#include <lvgl.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <Update.h>

namespace {

Preferences s_prefs;
WebServer s_server(80);
DNSServer s_dns;

bool s_dns_running = false;
bool s_mdns_started = false;
bool s_server_started = false;
bool s_reboot_pending = false;
uint32_t s_reboot_at_ms = 0;
uint32_t s_last_wifi_check_ms = 0;
uint8_t s_wifi_retry_count = 0;

static String htmlEscape(const char *src) {
    String out;
    if (!src) return out;
    for (const char *p = src; *p; ++p) {
        switch (*p) {
            case '&':  out += "&amp;"; break;
            case '<':  out += "&lt;"; break;
            case '>':  out += "&gt;"; break;
            case '"':  out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default:   out += *p; break;
        }
    }
    return out;
}

static String buildPortalCss() {
    return F(
        "<style>"
        "*{box-sizing:border-box;margin:0;padding:0}"
        "body{font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif;"
        "background:#033028;color:#F8F7F4;min-height:100vh;padding:20px 14px;display:flex;justify-content:center}"
        ".wrap{width:100%;max-width:480px}"
        ".hdr{display:flex;align-items:center;gap:14px;margin-bottom:18px}"
        ".hdr img{width:46px;height:46px;border-radius:10px;border:1px solid #0E6353}"
        ".hdr h1{font-size:1.25rem;color:#BBFF00;letter-spacing:.3px}"
        ".hdr p{font-size:.82rem;color:#9BB5AE;margin-top:2px}"
        ".nav{display:flex;gap:8px;margin-bottom:16px}"
        ".nav a{flex:1;text-align:center;padding:10px;border-radius:10px;text-decoration:none;"
        "font-weight:700;font-size:.9rem;background:#063D33;color:#F8F7F4;border:1px solid #0E6353}"
        ".nav a.act{background:#BBFF00;color:#033028;border-color:#BBFF00}"
        ".card{background:#063D33;border:1px solid #0E6353;border-radius:14px;padding:18px;margin-bottom:14px}"
        ".card h2{font-size:.95rem;color:#BBFF00;margin-bottom:12px;text-transform:uppercase;letter-spacing:.6px}"
        "label{display:block;font-size:.8rem;color:#9BB5AE;margin:10px 0 4px}"
        "input[type=text],input[type=password],input[type=number]{width:100%;padding:11px 12px;"
        "border-radius:10px;border:1px solid #0E6353;background:#033028;color:#F8F7F4;font-size:.95rem}"
        "input:focus{outline:none;border-color:#BBFF00}"
        ".row{display:flex;gap:10px}.row>div{flex:1}"
        ".chk{display:flex;align-items:center;gap:10px;margin-top:12px;font-size:.88rem;color:#F8F7F4}"
        ".chk input{width:18px;height:18px;accent-color:#BBFF00}"
        "button,.btn{width:100%;margin-top:16px;padding:13px;border:none;border-radius:11px;"
        "background:#BBFF00;color:#033028;font-weight:800;font-size:1rem;cursor:pointer}"
        "button:disabled{opacity:.5;cursor:not-allowed}"
        ".meta{display:grid;grid-template-columns:1fr 1fr;gap:8px;font-size:.82rem}"
        ".meta div{background:#033028;padding:9px 10px;border-radius:9px;border:1px solid #0E6353}"
        ".meta span{display:block;color:#9BB5AE;font-size:.72rem}"
        ".meta b{color:#F8F7F4}.ok{color:#BBFF00!important}.warn{color:#FB923C!important}"
        ".prog{height:18px;background:#033028;border-radius:9px;overflow:hidden;border:1px solid #0E6353;margin-top:14px}"
        ".bar{height:100%;width:0;background:#BBFF00;transition:width .15s}"
        ".msg{margin-top:12px;font-size:.88rem;color:#9BB5AE;text-align:center}"
        "input[type=file]{width:100%;padding:14px;border:2px dashed #0E6353;border-radius:10px;"
        "background:#033028;color:#F8F7F4;cursor:pointer}"
        "</style>"
    );
}

static void handleRoot() {
    String html;
    html.reserve(6400);
    html += F("<!doctype html><html lang='de'><head><meta charset='utf-8'>"
              "<meta name='viewport' content='width=device-width,initial-scale=1'>"
              "<title>Blütenwerk Growzelt-Panel</title>"
              "<link rel='icon' href='");
    html += BW_LOGO_DATA_URI;
    html += F("'>");
    html += buildPortalCss();
    html += F("</head><body><div class='wrap'><div class='hdr'><img src='");
    html += BW_LOGO_DATA_URI;
    html += F("' alt='Blütenwerk'><div><h1>BLÜTENWERK PANEL</h1>"
              "<p>Growzelt-Touchpanel · FW v" FW_VERSION " · " MDNS_HOSTNAME ".local</p></div></div>"
              "<div class='nav'><a class='act' href='/'>Setup</a><a href='/ota'>Firmware OTA</a></div>");

    html += F("<div class='card'><h2>Status</h2><div class='meta'>");
    html += F("<div><span>WLAN</span><b class='");
    html += g_state.wifi_connected ? "ok'>Verbunden" : (g_state.ap_mode ? "warn'>Setup-AP" : "warn'>Getrennt");
    html += F("</b></div><div><span>IP-Adresse</span><b>");
    html += g_state.ip_str;
    html += F("</b></div><div><span>Mosquitto MQTT</span><b class='");
    html += g_state.mqtt_connected ? "ok'>Online" : "warn'>Offline";
    html += F("</b></div><div><span>Freier Speicher</span><b>");
    html += String(ESP.getFreeHeap() / 1024) + " KB / PSRAM " + String(ESP.getFreePsram() / 1024) + " KB";
    html += F("</b></div></div></div>");

    html += F("<form class='card' method='POST' action='/save'>"
              "<h2>WLAN &amp; Mosquitto MQTT</h2>"
              "<label>WLAN SSID</label>"
              "<input type='text' name='ssid' maxlength='63' value='");
    html += htmlEscape(g_net_cfg.wifi_ssid);
    html += F("' placeholder='MeinWLAN' required>"
              "<label>WLAN Passwort</label>"
              "<input type='password' name='pass' maxlength='63' value='");
    html += htmlEscape(g_net_cfg.wifi_pass);
    html += F("' placeholder='Passwort'>"
              "<div class='row'><div><label>MQTT Broker (IP / Host)</label>"
              "<input type='text' name='m_host' maxlength='63' value='");
    html += htmlEscape(g_net_cfg.mqtt_host);
    html += F("' placeholder='192.168.1.10'></div>"
              "<div style='max-width:110px'><label>Port</label>"
              "<input type='number' name='m_port' min='1' max='65535' value='");
    html += String(g_net_cfg.mqtt_port);
    html += F("'></div></div>"
              "<div class='row'><div><label>MQTT Benutzer</label>"
              "<input type='text' name='m_user' maxlength='63' value='");
    html += htmlEscape(g_net_cfg.mqtt_user);
    html += F("' placeholder='mqtt_user'></div>"
              "<div><label>MQTT Passwort</label>"
              "<input type='password' name='m_pass' maxlength='63' value='");
    html += htmlEscape(g_net_cfg.mqtt_pass);
    html += F("' placeholder='••••••••'></div></div>"
              "<label>MQTT Topic-Präfix</label>"
              "<input type='text' name='m_pref' maxlength='31' value='");
    html += htmlEscape(g_net_cfg.mqtt_prefix);
    html += F("' placeholder='growzelt'>"
              "<label class='chk'><input type='checkbox' name='t_flip' value='1'");
    if (g_net_cfg.touch_flip) html += F(" checked");
    html += F("> Touch 180° drehen (nur falls Touch spiegelverkehrt)</label>"
              "<button type='submit'>Speichern &amp; Neustarten</button></form></div></body></html>");

    s_server.send(200, "text/html; charset=utf-8", html);
}

static void handleSave() {
    String ssid = s_server.arg("ssid");
    String pass = s_server.arg("pass");
    String mHost = s_server.arg("m_host");
    int mPort = s_server.arg("m_port").toInt();
    String mUser = s_server.arg("m_user");
    String mPass = s_server.arg("m_pass");
    String mPref = s_server.arg("m_pref");
    bool tFlip = s_server.hasArg("t_flip");

    ssid.trim();
    mHost.trim();
    mPref.trim();
    if (mPort <= 0 || mPort > 65535) mPort = 1883;
    if (mPref.isEmpty()) mPref = "growzelt";

    strncpy(g_net_cfg.wifi_ssid, ssid.c_str(), sizeof(g_net_cfg.wifi_ssid) - 1);
    g_net_cfg.wifi_ssid[sizeof(g_net_cfg.wifi_ssid) - 1] = '\0';
    strncpy(g_net_cfg.wifi_pass, pass.c_str(), sizeof(g_net_cfg.wifi_pass) - 1);
    g_net_cfg.wifi_pass[sizeof(g_net_cfg.wifi_pass) - 1] = '\0';
    strncpy(g_net_cfg.mqtt_host, mHost.c_str(), sizeof(g_net_cfg.mqtt_host) - 1);
    g_net_cfg.mqtt_host[sizeof(g_net_cfg.mqtt_host) - 1] = '\0';
    g_net_cfg.mqtt_port = (uint16_t)mPort;
    strncpy(g_net_cfg.mqtt_user, mUser.c_str(), sizeof(g_net_cfg.mqtt_user) - 1);
    g_net_cfg.mqtt_user[sizeof(g_net_cfg.mqtt_user) - 1] = '\0';
    strncpy(g_net_cfg.mqtt_pass, mPass.c_str(), sizeof(g_net_cfg.mqtt_pass) - 1);
    g_net_cfg.mqtt_pass[sizeof(g_net_cfg.mqtt_pass) - 1] = '\0';
    strncpy(g_net_cfg.mqtt_prefix, mPref.c_str(), sizeof(g_net_cfg.mqtt_prefix) - 1);
    g_net_cfg.mqtt_prefix[sizeof(g_net_cfg.mqtt_prefix) - 1] = '\0';
    g_net_cfg.touch_flip = tFlip;

    NetManager::saveConfig();

    String html;
    html += F("<!doctype html><html lang='de'><head><meta charset='utf-8'>"
              "<meta name='viewport' content='width=device-width,initial-scale=1'>"
              "<meta http-equiv='refresh' content='6;url=http://" MDNS_HOSTNAME ".local/'>"
              "<title>Gespeichert</title>");
    html += buildPortalCss();
    html += F("</head><body><div class='wrap'><div class='card' style='text-align:center'>"
              "<h2>Konfiguration gespeichert</h2>"
              "<p style='margin:10px 0;color:#F8F7F4'>Das Panel startet neu und verbindet sich mit dem WLAN.</p>"
              "<p style='color:#9BB5AE;font-size:.85rem'>Danach erreichbar unter <b>http://" MDNS_HOSTNAME ".local</b></p>"
              "</div></div></body></html>");
    s_server.send(200, "text/html; charset=utf-8", html);

    s_reboot_pending = true;
    s_reboot_at_ms = millis() + 1500;
}

static void handleOtaPage() {
    String html;
    html.reserve(5200);
    html += F("<!doctype html><html lang='de'><head><meta charset='utf-8'>"
              "<meta name='viewport' content='width=device-width,initial-scale=1'>"
              "<title>Blütenwerk OTA Update</title>"
              "<link rel='icon' href='");
    html += BW_LOGO_DATA_URI;
    html += F("'>");
    html += buildPortalCss();
    html += F("</head><body><div class='wrap'><div class='hdr'><img src='");
    html += BW_LOGO_DATA_URI;
    html += F("' alt='Blütenwerk'><div><h1>FIRMWARE OTA</h1>"
              "<p>Aktuelle Version: v" FW_VERSION " · Guition ESP32-S3-4848S040</p></div></div>"
              "<div class='nav'><a href='/'>Setup</a><a class='act' href='/ota'>Firmware OTA</a></div>"
              "<div class='card'><h2>firmware.bin hochladen</h2>"
              "<p style='font-size:.84rem;color:#9BB5AE;margin-bottom:12px'>"
              "Für Browser-OTA bitte <b>firmware.bin</b> auswählen (nicht factory.bin).</p>"
              "<input type='file' id='fw' accept='.bin'>"
              "<button id='btn' onclick='upload()'>Update starten</button>"
              "<div class='prog'><div class='bar' id='bar'></div></div>"
              "<div class='msg' id='msg'>Bereit</div></div></div>"
              "<script>"
              "function upload(){"
              "const f=document.getElementById('fw').files[0];"
              "if(!f){alert('Bitte firmware.bin auswählen');return;}"
              "const btn=document.getElementById('btn'),bar=document.getElementById('bar'),msg=document.getElementById('msg');"
              "btn.disabled=true;msg.textContent='Übertrage Firmware...';"
              "const fd=new FormData();fd.append('update',f,f.name);"
              "const x=new XMLHttpRequest();x.open('POST','/ota',true);"
              "x.upload.onprogress=e=>{if(e.lengthComputable){const p=Math.round(e.loaded*100/e.total);"
              "bar.style.width=p+'%';msg.textContent='Upload: '+p+' %';}};"
              "x.onload=()=>{if(x.status===200){bar.style.width='100%';msg.style.color='#BBFF00';"
              "msg.textContent='Erfolgreich! Panel startet neu...';setTimeout(()=>location.href='/',7000);}"
              "else{msg.style.color='#FB923C';msg.textContent='Fehler: '+x.responseText;btn.disabled=false;}};"
              "x.onerror=()=>{msg.style.color='#FB923C';msg.textContent='Verbindung unterbrochen';btn.disabled=false;};"
              "x.send(fd);}"
              "</script></body></html>");

    s_server.send(200, "text/html; charset=utf-8", html);
}

static void handleOtaUpload() {
    HTTPUpload &upload = s_server.upload();
    static size_t s_expected_size = 0;

    if (upload.status == UPLOAD_FILE_START) {
        Serial.printf("[OTA] Start: %s\n", upload.filename.c_str());
        g_state.ota_in_progress = true;
        g_state.ota_progress_pct = 0;
        s_expected_size = s_server.hasHeader("Content-Length")
                              ? (size_t)s_server.header("Content-Length").toInt()
                              : 0;
        DisplayHal::forceBacklightPercent(40); // Dim slightly during flash write
        UiManager::showOtaOverlay(0, "OTA Update startet...");

        if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) {
            Update.printError(Serial);
        }
    } else if (upload.status == UPLOAD_FILE_WRITE) {
        if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
            Update.printError(Serial);
        }
        uint8_t pct = 0;
        if (s_expected_size > 0) {
            uint32_t raw = (uint32_t)((upload.totalSize * 100ULL) / s_expected_size);
            pct = (raw > 99) ? 99 : (uint8_t)raw;
        }
        if (pct != g_state.ota_progress_pct) {
            g_state.ota_progress_pct = pct;
            UiManager::showOtaOverlay(pct, "Flashe Firmware...");
        }
    } else if (upload.status == UPLOAD_FILE_END) {
        if (Update.end(true)) {
            Serial.printf("[OTA] Success: %u bytes\n", upload.totalSize);
            g_state.ota_progress_pct = 100;
            UiManager::showOtaOverlay(100, "Fertig! Neustart...");
        } else {
            Update.printError(Serial);
            g_state.ota_in_progress = false;
            UiManager::showOtaOverlay(0, "OTA fehlgeschlagen!");
        }
    } else if (upload.status == UPLOAD_FILE_ABORTED) {
        Update.abort();
        g_state.ota_in_progress = false;
        Serial.println("[OTA] Aborted");
    }
}

static void handleOtaDone() {
    if (Update.hasError()) {
        s_server.send(500, "text/plain", Update.errorString());
        g_state.ota_in_progress = false;
    } else {
        s_server.send(200, "text/plain", "OK");
        s_reboot_pending = true;
        s_reboot_at_ms = millis() + 1200;
    }
}

static void handleApiStatus() {
    String json = "{";
    json += "\"fw\":\"" FW_VERSION "\",";
    json += "\"wifi\":" + String(g_state.wifi_connected ? "true" : "false") + ",";
    json += "\"ap\":" + String(g_state.ap_mode ? "true" : "false") + ",";
    json += "\"mqtt\":" + String(g_state.mqtt_connected ? "true" : "false") + ",";
    json += "\"ip\":\"" + String(g_state.ip_str) + "\",";
    json += "\"heap_kb\":" + String(ESP.getFreeHeap() / 1024) + ",";
    json += "\"psram_kb\":" + String(ESP.getFreePsram() / 1024) + ",";
    json += "\"bl_pct\":" + String(DisplayHal::getCurrentBacklightPercent()) + ",";
    json += "\"day\":" + String(g_state.is_day ? "true" : "false");
    json += "}";
    s_server.send(200, "application/json", json);
}

static void handleNotFound() {
    if (g_state.ap_mode) {
        s_server.sendHeader("Location", "http://192.168.4.1/", true);
        s_server.send(302, "text/plain", "");
        return;
    }
    s_server.send(404, "text/plain", "Not Found");
}

static void startWebServer() {
    if (s_server_started) return;
    static const char *headerKeys[] = {"Content-Length"};
    s_server.collectHeaders(headerKeys, 1);

    s_server.on("/", HTTP_GET, handleRoot);
    s_server.on("/save", HTTP_POST, handleSave);
    s_server.on("/ota", HTTP_GET, handleOtaPage);
    s_server.on("/ota", HTTP_POST, handleOtaDone, handleOtaUpload);
    s_server.on("/api/status", HTTP_GET, handleApiStatus);
    s_server.onNotFound(handleNotFound);
    s_server.begin();
    s_server_started = true;
    Serial.println("[NET] HTTP Server started on port 80 (/ and /ota)");
}

static void startMdnsIfReady() {
    if (s_mdns_started || !g_state.wifi_connected) return;
    if (MDNS.begin(MDNS_HOSTNAME)) {
        MDNS.addService("http", "tcp", 80);
        s_mdns_started = true;
        Serial.printf("[NET] mDNS ready: http://%s.local/\n", MDNS_HOSTNAME);
    }
}

} // namespace

namespace NetManager {

void loadConfig() {
    memset(&g_net_cfg, 0, sizeof(g_net_cfg));
    g_net_cfg.mqtt_port = 1883;
    strncpy(g_net_cfg.mqtt_prefix, "growzelt", sizeof(g_net_cfg.mqtt_prefix) - 1);

    s_prefs.begin("bw_grow", true);
    s_prefs.getString("ssid", g_net_cfg.wifi_ssid, sizeof(g_net_cfg.wifi_ssid));
    s_prefs.getString("pass", g_net_cfg.wifi_pass, sizeof(g_net_cfg.wifi_pass));
    s_prefs.getString("m_host", g_net_cfg.mqtt_host, sizeof(g_net_cfg.mqtt_host));
    g_net_cfg.mqtt_port = s_prefs.getUShort("m_port", 1883);
    s_prefs.getString("m_user", g_net_cfg.mqtt_user, sizeof(g_net_cfg.mqtt_user));
    s_prefs.getString("m_pass", g_net_cfg.mqtt_pass, sizeof(g_net_cfg.mqtt_pass));
    String pref = s_prefs.getString("m_pref", "growzelt");
    if (!pref.isEmpty()) {
        strncpy(g_net_cfg.mqtt_prefix, pref.c_str(), sizeof(g_net_cfg.mqtt_prefix) - 1);
    }
    g_net_cfg.touch_flip = s_prefs.getBool("t_flip", false);
    s_prefs.end();
}

void saveConfig() {
    s_prefs.begin("bw_grow", false);
    s_prefs.putString("ssid", g_net_cfg.wifi_ssid);
    s_prefs.putString("pass", g_net_cfg.wifi_pass);
    s_prefs.putString("m_host", g_net_cfg.mqtt_host);
    s_prefs.putUShort("m_port", g_net_cfg.mqtt_port);
    s_prefs.putString("m_user", g_net_cfg.mqtt_user);
    s_prefs.putString("m_pass", g_net_cfg.mqtt_pass);
    s_prefs.putString("m_pref", g_net_cfg.mqtt_prefix);
    s_prefs.putBool("t_flip", g_net_cfg.touch_flip);
    s_prefs.end();
    Serial.println("[NET] Configuration saved to NVS");
}

bool isSetupConfigPresent() {
    return g_net_cfg.wifi_ssid[0] != '\0';
}

void startSetupAP() {
    Serial.printf("[NET] Starting fallback AP: %s\n", AP_SSID);
    WiFi.disconnect(true, false);
    delay(100);
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID); // Open AP for effortless smartphone onboarding
    delay(150);

    IPAddress apIp = WiFi.softAPIP();
    strncpy(g_state.ip_str, apIp.toString().c_str(), sizeof(g_state.ip_str) - 1);
    g_state.ap_mode = true;
    g_state.wifi_connected = false;
    g_state.mqtt_connected = false;
    g_state.dirty_net = true;

    s_dns.start(53, "*", apIp);
    s_dns_running = true;
    startWebServer();
    Serial.printf("[NET] Setup Portal at http://%s/\n", g_state.ip_str);
}

void begin() {
    WiFi.setHostname(MDNS_HOSTNAME);
    WiFi.setAutoReconnect(true);

    if (!isSetupConfigPresent()) {
        UiManager::updateBootSplash("Setup-AP: " AP_SSID);
        startSetupAP();
        return;
    }

    char msg[80];
    snprintf(msg, sizeof(msg), "Verbinde WLAN: %s", g_net_cfg.wifi_ssid);
    UiManager::updateBootSplash(msg);

    WiFi.mode(WIFI_STA);
    WiFi.begin(g_net_cfg.wifi_ssid, g_net_cfg.wifi_pass);

    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - start) < 9000UL) {
        lv_timer_handler();
        delay(25);
    }

    if (WiFi.status() == WL_CONNECTED) {
        g_state.wifi_connected = true;
        g_state.ap_mode = false;
        strncpy(g_state.ip_str, WiFi.localIP().toString().c_str(), sizeof(g_state.ip_str) - 1);
        g_state.dirty_net = true;
        startMdnsIfReady();
        startWebServer();
        Serial.printf("[NET] Wi-Fi connected: %s\n", g_state.ip_str);
    } else {
        Serial.println("[NET] Wi-Fi timeout on boot -> starting fallback AP");
        UiManager::updateBootSplash("Fallback-AP: " AP_SSID);
        startSetupAP();
    }
}

void loop() {
    if (s_reboot_pending && (int32_t)(millis() - s_reboot_at_ms) >= 0) {
        ESP.restart();
    }

    if (s_dns_running) {
        s_dns.processNextRequest();
    }
    if (s_server_started) {
        s_server.handleClient();
    }

    // Periodic Wi-Fi link supervision (only in STA mode)
    uint32_t now = millis();
    if (!g_state.ap_mode && (now - s_last_wifi_check_ms) >= 3000UL) {
        s_last_wifi_check_ms = now;
        bool connected = (WiFi.status() == WL_CONNECTED);
        if (connected != g_state.wifi_connected) {
            g_state.wifi_connected = connected;
            if (connected) {
                strncpy(g_state.ip_str, WiFi.localIP().toString().c_str(), sizeof(g_state.ip_str) - 1);
                s_wifi_retry_count = 0;
                startMdnsIfReady();
                startWebServer();
            } else {
                strncpy(g_state.ip_str, "Getrennt", sizeof(g_state.ip_str) - 1);
                g_state.mqtt_connected = false;
            }
            g_state.dirty_net = true;
        }
        if (!connected && isSetupConfigPresent()) {
            s_wifi_retry_count++;
            if (s_wifi_retry_count == 5) {
                WiFi.reconnect();
            } else if (s_wifi_retry_count >= 20) {
                // After ~60s offline, keep retrying periodically without blocking UI
                s_wifi_retry_count = 0;
                WiFi.reconnect();
            }
        }
    }
}

} // namespace NetManager
