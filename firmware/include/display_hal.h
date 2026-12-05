#pragma once
#include <stdint.h>
#include <stdbool.h>

namespace DisplayHal {
    bool begin();
    void setRotation180(bool flip180);
    void enableBacklightAfterBoot();
    void updateBacklight(bool isDayPhase);
    void forceBacklightPercent(uint8_t pct);
    void resumeBacklightAuto();
    uint8_t getCurrentBacklightPercent();
    bool isDisplayAsleep();
}
