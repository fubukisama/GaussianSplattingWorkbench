// No windows or external inputs. The public crop command has no cancel switch.
// Exercise the worker's normal cancellation callback with an actual deletion mask.
#include "SourceCropPartition.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFileInfo>
#include <cstdio>

static bool put(const QString &path, const QByteArray &bytes) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::NewOnly)
        && f.write(bytes) == bytes.size() && f.flush();
}

static QByteArray get(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    using namespace gsw::crop;
    QTemporaryDir root;
    if (!root.isValid()) return 1;
    const auto source = root.filePath("survey.ply");
    const auto destination = root.filePath("published");
    const QByteArray header = "ply\nformat ascii 1.0\nelement vertex 4\nproperty double X\n"
                              "property double y\nproperty double Z\nproperty uint id\nend_header\n";
    const QByteArray rows = "10 0 0 9\n11 0 0 7\n11 0 0 8\n13 0 0 11\n";
    const auto original = header + rows;
    const auto sha = QCryptographicHash::hash(original, QCryptographicHash::Sha256).toHex();
    if (!put(source, original)) return 2;
    for (int stop : {59, 78, -1, 0}) {
        QTemporaryDir txn(root.filePath("cloud-crop-XXXXXX"));
        QTemporaryDir spool(root.filePath("cloud-crop-spool-XXXXXX"));
        if (!txn.isValid() || !spool.isValid() || QFileInfo::exists(destination)
            || !put(txn.filePath("mask.bits"), QByteArray(1, 2))) return 3;
        Request request;
        request.source = source;
        request.ownedSpool = spool.path();
        request.maskBits = 4;
        request.editSourceSha256 = QString::fromLatin1(stop < 0 ? QByteArray(64, '0') : sha);
        request.region.low = {10, -1, -1};
        request.region.high = {12, 1, 1};
        int last = -1;
        const auto result = runWorker(request, QDir(txn.path()), [&](int tick) {
            last = tick;
            return stop > 0 && tick >= stop;
        });
        std::printf("stop=%d last=%d cancelled=%d ok=%d\n", stop, last,
                    int(result.cancelled), int(result.ok));
        if (get(source) != original || get(txn.filePath("mask.bits")) != QByteArray(1, 2)) return 4;
        if (stop) {
            if (result.ok || !result.manifest.isEmpty() || QFileInfo::exists(destination)
                || QFileInfo::exists(txn.filePath("tiles/crop.json"))) return 5;
            if (stop > 0 && (!result.cancelled || last < stop || last == 100)) return 6;
            if (stop < 0 && (result.cancelled || result.error != changed())) return 7;
            continue;
        }
        if (!result.ok || result.cancelled || last != 100 || result.manifest["keptPoints"].toInt() != 2
            || result.manifest["sourceSha256"].toString() != QString::fromLatin1(sha)
            || !publishDirectory(QDir(txn.path()), destination)) return 8;
        auto expected = header;
        expected.replace("vertex 4", "vertex 2");
        if (get(QDir(destination).filePath("crop.ply")) != expected + "10 0 0 9\n11 0 0 8\n") return 9;
    }
    return get(source) == original ? 0 : 10;
}
