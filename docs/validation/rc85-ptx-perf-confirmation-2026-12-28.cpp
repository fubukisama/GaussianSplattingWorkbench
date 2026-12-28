// Linux QtCore measurement driver. Invoke only with the synthetic test script.
#include "PtxImport.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <cstdio>
#include <ctime>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size()!=6 || !QDir(args[2]).isEmpty()) return 2;
    const int stop=args[3].toInt(), runs=args[4].toInt(), expectedLayers=args[5].toInt();
    if (runs!=1 && runs!=2) return 3;
    for (int i=0;i<runs;++i) {
        QElapsedTimer timer;
        QByteArray ticks;
        qint64 last=0, maxGap=0, mid=0, cancel=0;
        const auto cpu=std::clock();
        timer.start();
        auto r=gsw::ptx::readCyclone(args[1],args[2],[&](int pc){
            const auto ns=timer.nsecsElapsed();
            maxGap=qMax(maxGap,ns-last);
            last=ns;
            if (pc==50 && !mid) mid=ns;
            ticks.append(char(pc));
            if (pc>=stop) { cancel=ns;return false; }
            return true;
        });
        const auto elapsed=timer.nsecsElapsed();
        const auto used=std::clock()-cpu;
        if (i+1<runs) {
            if (!r.stage || r.layers.size()!=expectedLayers || r.cancelled || !r.error.isEmpty()) return 4;
            continue; // release the previous stages before measuring a second import
        }
        QFile proc("/proc/self/status");
        if (!proc.open(QIODevice::ReadOnly)) return 5;
        int peak=0;
        for (const auto &line:proc.readAll().split('\n'))
            if (line.startsWith("VmHWM:")) peak=line.simplified().split(' ').at(1).toInt();
        if (peak<=0) return 6;
        QJsonArray layers;
        for (const auto &layer:r.layers) layers.append(layer.metadata);
        if (r.stage) r.stage->setAutoRemove(false); // temporary workspace belongs to Python
        auto ms=[](qint64 ns){ return ns/1e6; };
        QJsonObject timing{{"wall_ms",ms(elapsed)},{"cpu_ms",1000.*used/CLOCKS_PER_SEC},
            {"validate_ms",ms(mid)},{"write_pass_ms",mid?ms(elapsed-mid):0.},
            {"max_poll_gap_ms",ms(maxGap)},{"cancel_return_ms",cancel?ms(elapsed-cancel):0.},
            {"rss_KiB",peak}};
        QJsonObject result{{"timing",timing},{"qt",qVersion()},{"progress",QString::fromLatin1(ticks.toHex())},
            {"error",r.error},{"cancelled",r.cancelled},{"staged",bool(r.stage)},{"layers",layers}};
        std::puts(QJsonDocument(result).toJson(QJsonDocument::Compact).constData());
    }
}
