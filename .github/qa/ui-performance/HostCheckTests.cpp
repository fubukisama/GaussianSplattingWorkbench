#include "HostCheck.h"

#include <iostream>

int main() {
    // Independent 64 Hz trace. One changed window must block the entire launch.
    HostTrace trace;
    trace.fill({5.0, 1000.0, 15.625, 64});
    trace[4].busyPercent = 60.0;
    if (rejectHost(trace) != "busy_window") {
        std::cerr << "A transient load spike must stop collection before A or B starts.\n";
        return 1;
    }
    trace.fill({18.0, 1000.0, 15.625, 64});
    if (rejectHost(trace) != "sustained_load") return 2;
    trace.fill({5.0, 1000.0, 15.625, 64});
    trace[5].refreshes = 0;
    if (rejectHost(trace) != "display_cadence") return 3;
    trace[5].refreshes = 59;
    if (rejectHost(trace) != "display_cadence") return 4;
    trace[5] = {5.0, 1000.0, 20.0, 50};
    if (rejectHost(trace) != "display_mode_changed") return 5;
    trace[5] = {5.0, 1500.0, 15.625, 96};
    if (rejectHost(trace) != "scheduler_stall") return 6;
    trace[5] = {5.0, 1000.0, 15.625, 63};
    if (!rejectHost(trace).empty()) return 7;
    trace[5] = {5.0, 1000.0, 15.6251, 64}; // one 10 MHz QPC tick
    if (!rejectHost(trace).empty()) return 8;
    trace[5].busyPercent = -1.0;
    if (rejectHost(trace) != "invalid_cpu_clock") return 9;
    // A quiet desktop with only one observed composition per second is
    // insufficient evidence even when the nominal period is exactly 64 Hz.
    trace.fill({0.0, 1045.5568, 15.625, 1});
    if (rejectHost(trace) != "display_cadence") return 10;
    trace.fill({1.0, 1045.5568, 15.625, 67});
    if (!rejectHost(trace).empty()) return 11;
    return 0;
}
