// Linux QtCore validation driver for the native desktop text import worker.
// Use from the companion script, which owns the temporary fixture directory.
#include "TextPointImport.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <sys/resource.h>
#include <algorithm>
#include <cstdio>
#include <ctime>

int main(int argc, char **argv) {
    using namespace gsw::textpoints;
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() != 5 || !QDir(args[3]).isEmpty()) return 2;
    const int stop = args[4].toInt();
#ifdef REPEAT_TEXT_IMPORT
    // A second import in the same process, after the first stage is released.
    for (int iteration = 0; iteration < 2; ++iteration) {
#endif
    QElapsedTimer timer;
    const auto cpu = std::clock();
    timer.start();
    const auto preview = inspect(args[2]);
    auto map = preview.suggested;
    if (args[1] == "flags") {
        map.color = ColorScale::Word;
        map.colorValidityColumn = 6;
        map.col[6] = 7;
        map.intensityValidityColumn = 8;
    }
    const auto inspected = timer.nsecsElapsed();
    qint64 midpoint = 0, previous = inspected, maxGap = 0, cancel = 0;
    QByteArray polls;
    auto result = convert(preview, map, args[3], [&](int pc) {
        const auto now = timer.nsecsElapsed();
        maxGap = std::max(maxGap, now - previous);
        previous = now;
        if (pc == 50 && !midpoint) midpoint = now;
        polls.append(char(pc));
        if (pc >= stop) { cancel = now; return false; }
        return true;
    });
    const auto ns = timer.nsecsElapsed();
    const auto elapsedCpu = std::clock() - cpu;
#ifdef REPEAT_TEXT_IMPORT
    if (!iteration) {
        if (!result.stage) return 6;
        continue;
    }
#endif
    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage)) return 3;
    // ru_maxrss can include the Python parent's previous high water mark on Linux.
    QFile status("/proc/self/status");
    if (!status.open(QIODevice::ReadOnly)) return 4;
    int peak = 0;
    for (const auto &line : status.readAll().split('\n'))
        if (line.startsWith("VmHWM:")) peak = line.simplified().split(' ').at(1).toInt();
    if (peak <= 0) return 5;
    if (result.stage) result.stage->setAutoRemove(false); // checked by the Python parent
    QJsonObject outcome{
        {"metadata", result.metadata}, {"error", result.error}, {"cancelled", result.cancelled},
        {"stage", bool(result.stage)}, {"path", !result.path.isEmpty()},
        {"polls", QString::fromLatin1(polls.toHex())}, {"standard", preview.standard},
        {"width", preview.width}, {"qt", qVersion()}
    };
    outcome["timing"] = QJsonObject{
        {"wall_ms", ns / 1e6}, {"cpu_ms", elapsedCpu * 1000. / CLOCKS_PER_SEC},
        {"inspect_ms", inspected / 1e6}, {"first_ms", (midpoint ? midpoint - inspected : 0) / 1e6},
        {"second_ms", (midpoint ? ns - midpoint : 0) / 1e6},
        {"max_poll_gap_ms", maxGap / 1e6}, {"cancel_return_ms", (cancel ? ns - cancel : 0) / 1e6},
        {"rss_KiB", peak}, {"sys_ms", usage.ru_stime.tv_sec * 1000. + usage.ru_stime.tv_usec / 1000.},
        {"minor_faults", qint64(usage.ru_minflt)}
    };
    std::puts(QJsonDocument(outcome).toJson(QJsonDocument::Compact).constData());
#ifdef REPEAT_TEXT_IMPORT
    }
#endif
}
