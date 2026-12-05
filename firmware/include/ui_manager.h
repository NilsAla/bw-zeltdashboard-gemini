#pragma once
#include <stdint.h>
#include <stdbool.h>

namespace UiManager {
    void showBootSplash(const char *subtitle);
    void updateBootSplash(const char *subtitle);
    void buildDashboard();
    void loop();
    void showOtaOverlay(uint8_t pct, const char *status);
}
