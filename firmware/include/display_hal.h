#pragma once
#include <stdint.h>
#include <stdbool.h>

namespace DisplayHal {
    bool begin();
    void setTouchFlip(bool flip180);
    void updateBacklight(bool isDayPhase);
    void forceBacklightPercent(uint8_t pct);
    uint8_t getCurrentBacklightPercent();
    bool isDisplayAsleep();
}
