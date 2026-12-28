// Linux CPU benchmark for synthetic fixtures in a fresh per-trial directory.
#include "ModelExport.h"
#include "SpzIO.h"
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <cstdio>
#include <ctime>

struct Stamp {
    double elapsed, cpu;
    static double read(clockid_t clock) {
        timespec t{};
        if (clock_gettime(clock, &t)) std::abort();
        return 1000.0 * t.tv_sec + t.tv_nsec / 1e6;
    }
    static Stamp now() { return {read(CLOCK_MONOTONIC), read(CLOCK_PROCESS_CPUTIME_ID)}; }
};
struct Interval {
    Stamp start{}, end{};
    void print() const {
        std::printf("%.6f %.6f ", end.elapsed - start.elapsed, end.cpu - start.cpu);
    }
};
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QFile marker("case");
    if (argc != 3 || !marker.open(QIODevice::ReadOnly) || marker.readAll() != "RC106\n" ||
        QFileInfo::exists("packet.spz") || QFileInfo::exists("work.ply")) return 64;
    gsw::ModelExportOptions opt;
    opt.sourcePath = "../source.ply";
    opt.destinationPath = "packet.spz";
    opt.format = gsw::ModelExportFormat::Spz;
    opt.spzVersion = app.arguments().at(1).toInt();
    opt.spzQuality = app.arguments().at(2).toInt();
    Interval write, pack, ingest, unpack;
    opt.progress = [&](int p) {
        if (p == 65) pack.start = Stamp::now();
        if (p == 90 && !pack.end.elapsed) pack.end = Stamp::now();
        return false;
    };
    write.start = Stamp::now();
    auto a = gsw::exportModelFile(opt);
    write.end = Stamp::now();
    if (!a.success) { std::fprintf(stderr, "%s\n", qPrintable(a.error)); return 2; }
    ingest.start = Stamp::now();
    auto b = gsw::importSpzToPly("packet.spz", "work.ply", [&](int p) {
        if (p == 10) unpack.start = Stamp::now();
        if (p == 40 && !unpack.end.elapsed) unpack.end = Stamp::now();
        return false;
    });
    ingest.end = Stamp::now();
    if (!b.success) { std::fprintf(stderr, "%s\n", qPrintable(b.error)); return 3; }
    if (!(write.start.elapsed <= pack.start.elapsed && pack.start.elapsed < pack.end.elapsed &&
          pack.end.elapsed <= write.end.elapsed && ingest.start.elapsed <= unpack.start.elapsed &&
          unpack.start.elapsed < unpack.end.elapsed && unpack.end.elapsed <= ingest.end.elapsed)) return 4;
    std::printf("RC106 ");
    write.print(); pack.print(); ingest.print(); unpack.print();
    std::puts("");
}
