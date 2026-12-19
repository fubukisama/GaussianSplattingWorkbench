#include "HostCheck.h"
#include "PresentationClock.h"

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
    // A completed marker every 15.625 ms on a 10 MHz reference clock.
    const Stamp first{1, 10000000, 50000000, 5000};
    const Stamp second{2, 10156250, 50156250, 5015};
    if (!rejectInterval(first, second, 10000000, 15.625).empty()) return 12;
    auto bad = second;
    bad.sequence = 3;
    if (rejectInterval(first, bad, 10000000, 15.625) != "missing_completion") return 13;
    bad = {2, 10000100, 50000100, 5000};
    if (rejectInterval(first, bad, 10000000, 15.625) != "instant_completion") return 14;
    bad = {2, 11000000, 51000000, 5100};
    if (rejectInterval(first, bad, 10000000, 15.625) != "stalled_completion") return 15;
    bad = second;
    bad.unbiased = first.unbiased;
    if (rejectInterval(first, bad, 10000000, 15.625) != "clock_disagreement") return 16;
    // The first live probe reported 46.895 ms at the 64 Hz boundary.
    bad = {2, 10468950, 50468952, 5047};
    if (rejectInterval(first, bad, 10000000, 15.625) != "stalled_completion") return 17;
    // A slow producer must not make an immediately returning wait look reliable.
    if (validOutputWait(10156150, second, 10000000)) return 18;
    if (!validOutputWait(10010000, second, 10000000)) return 19;
    return 0;
}
