#pragma once
#include <stdint.h>
#include <stdbool.h>

namespace MqttBridge {
    void begin();
    void loop();
    void reconnectNow();

    // Commands ESP32 -> Home Assistant (growzelt/cmd/+)
    void sendWater(uint8_t pot, uint16_t ml);
    void sendDrain(uint8_t pot, float ec, float ph);
    void sendTopped(uint8_t pot);
    void sendCanisterStart(uint16_t liters, char mixCode);
    void sendCanisterEmpty();
    void sendSaucerAck();
    void sendCalibrate(const char *pen); // "ph" or "ec"
    void sendMixSelect(char mixCode);    // 'A', 'B', or 'C'
    void sendPlantsConfig();
    void sendPotStrain(uint8_t pot, uint8_t strainIdx, const char *strainName, const char *potName);
    void sendClimateLimits();
    void sendSyncRequest();
}
