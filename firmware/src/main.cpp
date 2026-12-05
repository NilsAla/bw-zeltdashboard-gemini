#include <Arduino.h>
#include "config.h"
#include "app_state.h"
#include "display_hal.h"
#include "net_manager.h"
#include "mqtt_client.h"
#include "ui_manager.h"

AppState g_state;
NetConfig g_net_cfg;

void setup() {
    Serial.begin(115200);
    delay(150);
    Serial.println();
    Serial.println("===================================================");
    Serial.println("  Blütenwerk Münster e.V. — Growzelt-Touchpanel");
    Serial.printf("  Firmware v%s | Guition ESP32-S3-4848S040\n", FW_VERSION);
    Serial.printf("  Flash: %u MB | PSRAM: %u KB\n",
                  ESP.getFlashChipSize() / (1024 * 1024),
                  ESP.getPsramSize() / 1024);
    Serial.println("===================================================");

    g_state.initDefaults();
    NetManager::loadConfig();

    if (!DisplayHal::begin()) {
        Serial.println("[MAIN] FATAL: Display HAL failed to initialize!");
        while (true) {
            delay(1000);
        }
    }

    UiManager::showBootSplash("Initialisiere Netzwerk...");
    NetManager::begin();
    MqttBridge::begin();

    UiManager::buildDashboard();
    Serial.println("[MAIN] Dashboard ready!");
}

void loop() {
    NetManager::loop();
    MqttBridge::loop();
    DisplayHal::updateBacklight(g_state.is_day);
    UiManager::loop();
    delay(5);
}
