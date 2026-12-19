#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <wrl/client.h>

#include "HostCheck.h"
#include "PresentationClock.h"

#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Microsoft::WRL::ComPtr;

struct Snapshot {
    std::int64_t idle, total, period;
};

std::int64_t ticks(FILETIME value) {
    return (std::int64_t(value.dwHighDateTime) << 32) | value.dwLowDateTime;
}

Snapshot snapshot() {
    DWM_TIMING_INFO info{};
    info.cbSize = sizeof(info);
    if (FAILED(DwmGetCompositionTimingInfo(nullptr, &info)) || info.qpcRefreshPeriod == 0)
        throw std::runtime_error("display_clock_unavailable");
    FILETIME idle, kernel, user;
    if (!GetSystemTimes(&idle, &kernel, &user))
        throw std::runtime_error("host_clock_unavailable");
    // Kernel includes idle. Only the reference period comes from DWM timing;
    // cRefresh does not continuously advance on the hosted desktop.
    return {ticks(idle), ticks(kernel) + ticks(user), std::int64_t(info.qpcRefreshPeriod)};
}

// WARP draws the marker but does not own the desktop output. Resolve the
// actual HMONITOR separately. Never substitute another display or a timer.
class DisplayClock {
    ComPtr<IDXGIFactory1> factory;
    ComPtr<IDXGIOutput> output;
    HMONITOR monitor{};

public:
    explicit DisplayClock(HWND hwnd) {
        monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONULL);
        if (!monitor || FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))
            throw std::runtime_error("display_factory_unavailable");
        for (UINT i = 0; ; ++i) {
            ComPtr<IDXGIAdapter1> adapter;
            const auto hr = factory->EnumAdapters1(i, &adapter);
            if (hr == DXGI_ERROR_NOT_FOUND) break;
            if (FAILED(hr)) throw std::runtime_error("display_adapter_unavailable");
            for (UINT j = 0; ; ++j) {
                ComPtr<IDXGIOutput> candidate;
                const auto status = adapter->EnumOutputs(j, &candidate);
                if (status == DXGI_ERROR_NOT_FOUND) break;
                if (FAILED(status)) throw std::runtime_error("output_enumeration_failed");
                DXGI_OUTPUT_DESC desc{};
                if (SUCCEEDED(candidate->GetDesc(&desc)) && desc.AttachedToDesktop && desc.Monitor == monitor) {
                    output = candidate;
                    return;
                }
            }
        }
        throw std::runtime_error("no_attached_marker_output");
    }

    std::int64_t wait(HWND hwnd) {
        if (!factory->IsCurrent() || MonitorFromWindow(hwnd, MONITOR_DEFAULTTONULL) != monitor)
            throw std::runtime_error("output_changed");
        LARGE_INTEGER start{};
        if (!QueryPerformanceCounter(&start)) throw std::runtime_error("counter_unavailable");
        if (output->WaitForVBlank() != S_OK) throw std::runtime_error("vblank_unavailable");
        return start.QuadPart;
    }
};

class Marker {
    HWND window;
    ComPtr<IDXGISwapChain> swap;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11RenderTargetView> view;

public:
    explicit Marker(HWND hwnd) : window(hwnd) {
        DXGI_SWAP_CHAIN_DESC desc{};
        desc.BufferDesc.Width = desc.BufferDesc.Height = 24;
        desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 1;
        desc.OutputWindow = window;
        desc.Windowed = TRUE;
        desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        ComPtr<ID3D11Device> device;
        ComPtr<ID3D11Texture2D> buffer;
        if (FAILED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
                   nullptr, 0, D3D11_SDK_VERSION, &desc, &swap, &device, nullptr, &context)) ||
            FAILED(swap->GetBuffer(0, IID_PPV_ARGS(&buffer))) ||
            FAILED(device->CreateRenderTargetView(buffer.Get(), nullptr, &view)))
            throw std::runtime_error("marker_surface_unavailable");
    }

    Stamp present(DisplayClock& output) {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (!IsWindowVisible(window) || IsIconic(window))
            throw std::runtime_error("marker_unexposed");
        static constexpr float colors[][4] = {{0.1f, 0.3f, 0.9f, 1}, {0.9f, 0.6f, 0.1f, 1}};
        context->ClearRenderTargetView(view.Get(), colors[submitted++ % 2]);
        // Do not pace the loop with a timer. A queued request is not a completion.
        if (swap->Present(0, 0) != S_OK) throw std::runtime_error("marker_present_failed");
        const auto waitStarted = output.wait(window);
        LARGE_INTEGER now{};
        ULONGLONG active{};
        if (!QueryPerformanceCounter(&now)) throw std::runtime_error("counter_unavailable");
        QueryUnbiasedInterruptTimePrecise(&active);
        const auto uptime = GetTickCount64();
        UINT serial{};
        if (swap->GetLastPresentCount(&serial) != S_OK)
            throw std::runtime_error("present_sequence_unavailable");
        return {serial, now.QuadPart, active, uptime, waitStarted};
    }

private:
    unsigned submitted = 0;
};

struct Record {
    HostTrace trace{};
    std::vector<Stamp> stamps;
    std::size_t count = 0;
    LARGE_INTEGER frequency{};
};

void collect(HWND window, Record& data) {
    if (!QueryPerformanceFrequency(&data.frequency) || data.frequency.QuadPart <= 0)
        throw std::runtime_error("host_frequency_unavailable");
    const auto hz = data.frequency.QuadPart;
    const double toMs = 1000.0 / hz;
    Marker marker(window);
    DisplayClock output(window);
    auto& stamps = data.stamps;
    stamps.reserve(4097);
    stamps.push_back(marker.present(output)); // first completion anchors the first interval
    auto prev = snapshot();
    for (auto& w : data.trace) {
        const auto begin = stamps.size() - 1;
        do {
            if (stamps.size() >= 4097) throw std::runtime_error("clock_trace_overflow");
            stamps.push_back(marker.present(output));
            if (!validOutputWait(stamps.back().waitStarted, stamps.back(), hz))
                throw std::runtime_error("unpaced_output_wait");
            const auto error = rejectInterval(stamps[stamps.size() - 2], stamps.back(),
                                              hz, prev.period * toMs);
            if (!error.empty()) throw std::runtime_error(std::string(error));
        } while (stamps.back().qpc - stamps[begin].qpc < hz);
        const auto next = snapshot();
        const auto total = next.total - prev.total;
        const auto idle = next.idle - prev.idle;
        if (total <= 0 || idle < 0 || idle > total)
            throw std::runtime_error("invalid_cpu_clock");
        w = {100.0 * (total - idle) / total, (stamps.back().qpc - stamps[begin].qpc) * toMs,
             next.period * toMs, std::int64_t(stamps.size() - begin - 1)};
        ++data.count;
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
                                  WS_POPUP | WS_VISIBLE | SS_BLACKRECT, 8, 8, 24, 24,
                                  nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    Record data;
    std::string reason;
    try {
        if (!marker) throw std::runtime_error("marker_unavailable");
        collect(marker, data);
        reason = rejectHost(data.trace);
    } catch (const std::runtime_error& e) {
        reason = e.what();
    }
    if (marker) DestroyWindow(marker);
    std::cout << std::setprecision(15) << "{\"cooldownSeconds\":" << cooldown
              << ",\"clock\":\"dxgi-marker-vblank/1\",\"qpcHz\":" << data.frequency.QuadPart
              << ",\"reason\":\"" << reason << "\",\"windows\":[";
    for (std::size_t i = 0; i < data.count; ++i) {
        const auto& w = data.trace[i];
        if (i) std::cout << ',';
        std::cout << "{\"busyPercent\":" << w.busyPercent << ",\"elapsedMs\":" << w.elapsedMs
                  << ",\"periodMs\":" << w.periodMs << ",\"refreshes\":" << w.refreshes << '}';
    }
    std::cout << "],\"completions\":[";
    for (const auto& stamp : data.stamps) {
        if (&stamp != &data.stamps.front()) std::cout << ',';
        std::cout << '[' << stamp.sequence << ',' << stamp.qpc << ','
                  << stamp.unbiased << ',' << stamp.uptime << ',' << stamp.waitStarted << ']';
    }
    std::cout << "]}" << std::endl;
    return reason.empty() ? 0 : 3;
}
