#pragma once

#include "AppConfig.h"
#include <cstdint>

namespace aq {

class ResourceMonitor {
public:
    ResourceMonitor();

    // Call once per rendered frame to track actual FPS
    void RecordFrame();

    // Call periodically (e.g., every ~1.0s) to refresh RAM, CPU %, FPS, and battery info.
    // Also returns true if laptop is currently running on battery.
    void Update(RuntimeStats& stats);

    // Lightweight immediate power check (safe to call every ~2-5s)
    bool QueryOnBattery(int* outBatteryPercent = nullptr) const;

private:
    static uint64_t FileTimeToUint64(uint32_t low, uint32_t high);

    uint32_t processorCount_ = 1;
    uint64_t lastWallTime100ns_ = 0;
    uint64_t lastProcTime100ns_ = 0;

    int64_t qpcFreq_ = 1;
    int64_t lastFpsSampleQpc_ = 0;
    int frameCounter_ = 0;
    float measuredFps_ = 0.0f;
    bool initialized_ = false;
};

} // namespace aq
