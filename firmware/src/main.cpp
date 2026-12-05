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
    Serial.printf("  Flash: %u MB | OPI PSRAM: %u KB | Heap: %u KB\n",
                  ESP.getFlashChipSize() / (1024 * 1024),
                  ESP.getPsramSize() / 1024,
                  ESP.getFreeHeap() / 1024);
    Serial.println("===================================================");

    if (ESP.getPsramSize() == 0) {
        Serial.println("[MAIN] WARNING: OPI PSRAM not detected! Check qio_opi flash/PSRAM config.");
    }

    g_state.initDefaults();
    NetManager::loadConfig();

    if (!DisplayHal::begin()) {
        Serial.println("[MAIN] FATAL: Display HAL failed to initialize!");
        while (true) {
            delay(1000);
        }
    }

    // Render clean dark-green splash BEFORE enabling backlight (zero white flash on boot)
    UiManager::showBootSplash("Initialisiere Netzwerk...");
    DisplayHal::enableBacklightAfterBoot();

    NetManager::begin();
    MqttBridge::begin();

    UiManager::buildDashboard();
    Serial.printf("[MAIN] Dashboard ready! Free Heap: %u KB | Free PSRAM: %u KB\n",
                  ESP.getFreeHeap() / 1024, ESP.getFreePsram() / 1024);
}

void loop() {
    NetManager::loop();
    MqttBridge::loop();
    DisplayHal::updateBacklight(g_state.is_day);
    UiManager::loop();
    delay(5);
}
