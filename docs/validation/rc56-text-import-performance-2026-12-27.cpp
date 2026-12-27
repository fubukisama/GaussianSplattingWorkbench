// SPDX-License-Identifier: MIT
// Linux/glibc, QtCore only. Called by the adjacent synthetic test driver.
#include "TextPointImport.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <algorithm>
#include <cstdio>
#include <malloc.h>
#include <sys/resource.h>

using namespace gsw::textpoints;

static qint64 heapBytes() {
    const auto info = mallinfo2();
    return qint64(info.uordblks + info.hblkhd);
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (argc != 3 || (args[1] != "time" && args[1] != "heap" && args[1] != "warm")) return 2;
    const auto path = args[2];
    if (!QFileInfo(path).isFile() || QFileInfo(path).size() >= 1024 * 1024) return 2;
    QTemporaryDir root;
    if (!root.isValid()) return 2;
    if (args[1] == "warm") {
        QByteArray reference;
        QJsonObject metadata;
        QJsonArray timings;
        qint64 prefix = 0;
        for (int i=0;i<=6;++i) {
            QElapsedTimer timer;
            timer.start();
            const auto p = inspect(path);
            if (!p.error.isEmpty() || !mappingError(p,p.suggested).isEmpty()) return 3;
            const auto preview = timer.nsecsElapsed();
            const auto r = convert(p,p.suggested,root.path());
            const auto total = timer.nsecsElapsed();
            if (!r.stage || r.cancelled || !r.error.isEmpty()) return 4;
            QFile out(r.path);
            if (!out.open(QIODevice::ReadOnly) || out.size() >= 1024 * 1024) return 6;
            const auto bytes = out.readAll();
            if (bytes.isEmpty() || bytes.size()!=out.size()) return 6;
            if (!i) {
                reference = bytes;
                metadata = r.metadata;
                prefix = p.prefixBytes;
            } else {
                if (reference != bytes || metadata != r.metadata || prefix != p.prefixBytes) return 8;
                timings.append(QJsonArray{preview,total-preview,total});
            }
        }
        QJsonObject data{{"metadata",metadata},{"qt",qVersion()},{"prefixBytes",prefix},{"ns",timings}};
        std::puts(QJsonDocument(data).toJson(QJsonDocument::Compact).constData());
        return std::fwrite(reference.constData(),1,size_t(reference.size()),stdout)==size_t(reference.size()) ? 0 : 7;
    }
    const bool memory = args[1] == "heap";
    const qint64 start = memory ? heapBytes() : 0;
    qint64 peak = start;
    int samples = 0;
    const auto sample = [&](int) {
        peak = std::max(peak,heapBytes());
        ++samples;
        return true;
    };
    std::function<bool(int)> progress;
    if (memory) progress = sample;

    QElapsedTimer timer;
    timer.start();
    const auto p = inspect(path);
    if (!p.error.isEmpty() || !mappingError(p,p.suggested).isEmpty()) return 3;
    if (memory) sample(0);
    const auto preview = timer.nsecsElapsed();
    const auto r = convert(p,p.suggested,root.path(),progress);
    const auto total = timer.nsecsElapsed();
    if (!r.stage || r.cancelled || !r.error.isEmpty()) return 4;

    QJsonObject data{{"metadata",r.metadata},{"qt",qVersion()},{"prefixBytes",p.prefixBytes}};
    if (memory) {
        sample(100);
        struct rusage usage{};
        if (getrusage(RUSAGE_SELF,&usage)) return 5;
        data["heapStart"] = start;
        data["heapSampleMax"] = peak;
        data["samples"] = samples;
        data["processMaxRssKiB"] = qint64(usage.ru_maxrss);
    } else {
        data["previewNs"] = preview;
        data["convertNs"] = total - preview;
        data["totalNs"] = total;
    }
    // Retrieve the committed bytes only after both measurement windows.
    QFile out(r.path);
    if (!out.open(QIODevice::ReadOnly) || out.size() >= 1024 * 1024) return 6;
    const auto bytes = out.readAll();
    if (bytes.size()!=out.size() || bytes.isEmpty()) return 6;
    std::puts(QJsonDocument(data).toJson(QJsonDocument::Compact).constData());
    return std::fwrite(bytes.constData(),1,size_t(bytes.size()),stdout)==size_t(bytes.size()) ? 0 : 7;
}
