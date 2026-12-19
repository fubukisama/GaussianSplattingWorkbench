#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>

#include "HostCheck.h"

#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
struct Snapshot {
    std::int64_t idle, total, clock, period, refresh;
};

std::int64_t ticks(FILETIME value) {
    return (std::int64_t(value.dwHighDateTime) << 32) | value.dwLowDateTime;
}

Snapshot capture(HWND marker, int offset) {
    // A tiny owned, non-activating surface keeps an idle desktop from reporting
    // a stale refresh counter. Both the surface and this process exit before A/B.
    if (!SetWindowPos(marker, nullptr, 8 + offset, 8, 0, 0,
                      SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOZORDER | SWP_SHOWWINDOW))
        throw std::runtime_error("marker_move_failed");
    MSG message{};
    while (PeekMessageW(&message, marker, 0, 0, PM_REMOVE))
        DispatchMessageW(&message);
    UpdateWindow(marker);
    if (FAILED(DwmFlush())) throw std::runtime_error("composition_unavailable");
    DWM_TIMING_INFO info{};
    info.cbSize = sizeof(info);
    if (FAILED(DwmGetCompositionTimingInfo(nullptr, &info)) || info.qpcRefreshPeriod == 0)
        throw std::runtime_error("display_clock_unavailable");
    LARGE_INTEGER now;
    FILETIME idle, kernel, user;
    if (!QueryPerformanceCounter(&now) || !GetSystemTimes(&idle, &kernel, &user))
        throw std::runtime_error("host_clock_unavailable");
    // GetSystemTimes includes idle in the kernel counter.
    return {ticks(idle), ticks(kernel) + ticks(user), now.QuadPart,
            std::int64_t(info.qpcRefreshPeriod), std::int64_t(info.cRefresh)};
}

void collect(HWND marker, HostTrace& trace, std::size_t& count) {
    LARGE_INTEGER frequency;
    if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0)
        throw std::runtime_error("host_frequency_unavailable");
    const double toMs = 1000.0 / frequency.QuadPart;
    auto prev = capture(marker, 0);
    int offset = 0;
    for (auto& w : trace) {
        Sleep(1000);
        const auto next = capture(marker, ++offset);
        const auto total = next.total - prev.total;
        const auto idle = next.idle - prev.idle;
        if (total <= 0 || idle < 0 || idle > total)
            throw std::runtime_error("invalid_cpu_clock");
        w = {100.0 * (total - idle) / total, (next.clock - prev.clock) * toMs,
             next.period * toMs, next.refresh - prev.refresh};
        ++count;
        if (std::abs(next.period - prev.period) * toMs > 0.001)
            throw std::runtime_error("display_mode_changed");
        prev = next;
    }
}
} // namespace

int main() {
    char actions[5]{};
    if (GetEnvironmentVariableA("GITHUB_ACTIONS", actions, sizeof(actions)) != 4 ||
        std::string_view(actions, 4) != "true") return 2;
    constexpr int cooldown = 30;
    Sleep(cooldown * 1000);
    HWND marker = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"",
                                  WS_POPUP | SS_BLACKRECT, 8, 8, 24, 24,
                                  nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    HostTrace trace{};
    std::string reason;
    std::size_t count = 0;
    try {
        if (!marker) throw std::runtime_error("marker_unavailable");
        collect(marker, trace, count);
        reason = rejectHost(trace);
    } catch (const std::runtime_error& e) {
        reason = e.what();
    }
    if (marker) DestroyWindow(marker);
    std::cout << std::setprecision(15) << "{\"cooldownSeconds\":" << cooldown
              << ",\"reason\":\"" << reason << "\",\"windows\":[";
    for (std::size_t i = 0; i < count; ++i) {
        const auto& w = trace[i];
        if (i) std::cout << ',';
        std::cout << "{\"busyPercent\":" << w.busyPercent << ",\"elapsedMs\":" << w.elapsedMs
                  << ",\"periodMs\":" << w.periodMs << ",\"refreshes\":" << w.refreshes << '}';
    }
    std::cout << "]}" << std::endl;
    return reason.empty() ? 0 : 3;
}
