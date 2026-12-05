#pragma once
#include <stdint.h>
#include <stdbool.h>

namespace NetManager {
    void loadConfig();
    void saveConfig();
    void loadPlantsConfig();
    void savePlantsConfig();
    void begin();
    void loop();
    void startSetupAP();
    bool isSetupConfigPresent();
}
