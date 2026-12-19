#pragma once

#include <cmath>
#include <cstdint>
#include <string_view>

// One entry after a successful Present AND output wait, never per request.
struct Stamp {
    std::uint64_t sequence;
    std::int64_t qpc;
    std::uint64_t unbiased, uptime;
    std::int64_t waitStarted = 0;
};

inline bool validOutputWait(std::int64_t begin, const Stamp& end, std::int64_t frequency) {
    return frequency > 0 && begin < end.qpc && (end.qpc - begin) * 1000.0 / frequency >= 0.05;
}

inline std::string_view rejectInterval(const Stamp& a, const Stamp& b,
                                       std::int64_t frequency, double periodMs) {
    if (b.sequence != a.sequence + 1) return "missing_completion";
    if (frequency <= 0 || b.qpc <= a.qpc || b.unbiased <= a.unbiased ||
        b.uptime < a.uptime || !std::isfinite(periodMs) || periodMs <= 0)
        return "clock_disagreement";
    const auto elapsed = (b.qpc - a.qpc) * 1000.0 / frequency;
    // Both high-resolution clocks must agree. GetTickCount64 is coarser.
    if (std::abs(elapsed - (b.unbiased - a.unbiased) / 10000.0) > 2.0 ||
        std::abs(elapsed - (b.uptime - a.uptime)) > 32.0)
        return "clock_disagreement";
    if (elapsed < periodMs / 20.0) return "instant_completion";
    if (elapsed > 3.0 * periodMs) return "stalled_completion";
    return {};
}
