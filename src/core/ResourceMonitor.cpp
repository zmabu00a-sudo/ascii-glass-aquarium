#include "ResourceMonitor.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <psapi.h>

#include <algorithm>

namespace aq {

uint64_t ResourceMonitor::FileTimeToUint64(uint32_t low, uint32_t high) {
    return (static_cast<uint64_t>(high) << 32) | static_cast<uint64_t>(low);
}

ResourceMonitor::ResourceMonitor() {
    SYSTEM_INFO sysInfo{};
    GetSystemInfo(&sysInfo);
    processorCount_ = sysInfo.dwNumberOfProcessors > 0 ? sysInfo.dwNumberOfProcessors : 1;

    LARGE_INTEGER freq{};
    QueryPerformanceFrequency(&freq);
    qpcFreq_ = freq.QuadPart > 0 ? freq.QuadPart : 1;

    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    lastFpsSampleQpc_ = now.QuadPart;

    FILETIME ftSys{};
    GetSystemTimeAsFileTime(&ftSys);
    lastWallTime100ns_ = FileTimeToUint64(ftSys.dwLowDateTime, ftSys.dwHighDateTime);

    FILETIME ftCreate{}, ftExit{}, ftKernel{}, ftUser{};
    if (GetProcessTimes(GetCurrentProcess(), &ftCreate, &ftExit, &ftKernel, &ftUser)) {
        lastProcTime100ns_ = FileTimeToUint64(ftKernel.dwLowDateTime, ftKernel.dwHighDateTime) +
                             FileTimeToUint64(ftUser.dwLowDateTime, ftUser.dwHighDateTime);
        initialized_ = true;
    }
}

void ResourceMonitor::RecordFrame() {
    ++frameCounter_;
}

bool ResourceMonitor::QueryOnBattery(int* outBatteryPercent) const {
    SYSTEM_POWER_STATUS sps{};
    if (!GetSystemPowerStatus(&sps)) {
        if (outBatteryPercent) *outBatteryPercent = 100;
        return false;
    }
    if (outBatteryPercent) {
        *outBatteryPercent = (sps.BatteryLifePercent <= 100) ? static_cast<int>(sps.BatteryLifePercent) : 100;
    }
    // Plugged into AC power (ACLineStatus == 1) must NEVER be clamped to battery saver FPS
    if (sps.ACLineStatus == 1) {
        return false;
    }
    // ACLineStatus == 0 means offline (running on battery); BatteryFlag 128 means no system battery
    const bool hasBattery = (sps.BatteryFlag != 128) && (sps.BatteryFlag != 255);
    return hasBattery && (sps.ACLineStatus == 0);
}

void ResourceMonitor::Update(RuntimeStats& stats) {
    // 1. RAM usage via GetProcessMemoryInfo
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
        stats.ramMB = static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
    }
    stats.ramLimitMB = kMaxRamBudgetMB;

    // 2. CPU % via GetProcessTimes delta / (wall delta * numCPUs)
    FILETIME ftSys{};
    GetSystemTimeAsFileTime(&ftSys);
    const uint64_t nowWall = FileTimeToUint64(ftSys.dwLowDateTime, ftSys.dwHighDateTime);

    FILETIME ftCreate{}, ftExit{}, ftKernel{}, ftUser{};
    if (GetProcessTimes(GetCurrentProcess(), &ftCreate, &ftExit, &ftKernel, &ftUser)) {
        const uint64_t nowProc = FileTimeToUint64(ftKernel.dwLowDateTime, ftKernel.dwHighDateTime) +
                                 FileTimeToUint64(ftUser.dwLowDateTime, ftUser.dwHighDateTime);
        if (initialized_ && nowWall > lastWallTime100ns_ && nowProc >= lastProcTime100ns_) {
            const double wallDelta = static_cast<double>(nowWall - lastWallTime100ns_);
            const double procDelta = static_cast<double>(nowProc - lastProcTime100ns_);
            const double cpu = (procDelta / (wallDelta * static_cast<double>(processorCount_))) * 100.0;
            stats.cpuPercent = std::clamp(cpu, 0.0, 100.0);
        }
        lastWallTime100ns_ = nowWall;
        lastProcTime100ns_ = nowProc;
        initialized_ = true;
    }

    // 3. Actual FPS
    LARGE_INTEGER nowQpc{};
    QueryPerformanceCounter(&nowQpc);
    const double elapsedSec = static_cast<double>(nowQpc.QuadPart - lastFpsSampleQpc_) / static_cast<double>(qpcFreq_);
    if (elapsedSec >= 0.25) {
        measuredFps_ = static_cast<float>(static_cast<double>(frameCounter_) / elapsedSec);
        frameCounter_ = 0;
        lastFpsSampleQpc_ = nowQpc.QuadPart;
    }
    stats.currentFps = measuredFps_;

    // 4. Laptop power status
    stats.onBattery = QueryOnBattery(&stats.batteryPercent);
}

} // namespace aq
