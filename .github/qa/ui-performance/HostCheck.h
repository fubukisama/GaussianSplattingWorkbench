#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

struct HostWindow {
    double busyPercent;
    double elapsedMs;
    double periodMs;
    std::int64_t refreshes;
};

using HostTrace = std::array<HostWindow, 8>;

// Fixed, arm-blind admission rules. No A/B observations enter this decision.
inline std::string_view rejectHost(const HostTrace& windows) {
    double totalBusy = 0;
    for (const auto& w : windows) {
        if (!std::isfinite(w.busyPercent) || w.busyPercent < 0 || w.busyPercent > 100)
            return "invalid_cpu_clock";
        if (w.busyPercent > 30.0)
            return "busy_window";
        totalBusy += w.busyPercent;
    }
    if (totalBusy > 15.0 * windows.size())
        return "sustained_load";
    for (const auto& w : windows) {
        if (!std::isfinite(w.elapsedMs) || w.elapsedMs < 950 || w.elapsedMs > 1250)
            return "scheduler_stall";
        // Compare the period to microsecond precision, not fractional QPC ticks.
        if (!std::isfinite(w.periodMs) || w.periodMs <= 0 ||
            std::abs(w.periodMs - windows.front().periodMs) > 0.001)
            return "display_mode_changed";
        // Two endpoint phases and one extra refresh for clock quantization.
        if (w.refreshes <= 0 || std::abs(w.refreshes - w.elapsedMs / w.periodMs) > 3.0)
            return "display_cadence";
    }
    return {};
}
