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
    const bool scan = app.arguments().contains(QStringLiteral("--scan"));
    const int count = scan ? 8192 : 4;
    QByteArray header = "ply\nformat ascii 1.0\nelement vertex 4\nproperty double X\n"
                              "property double y\nproperty double Z\nproperty uint id\nend_header\n";
    header.replace("vertex 4", "vertex " + QByteArray::number(count));
    QByteArray rows = "10 0 0 9\n11 0 0 7\n11 0 0 8\n13 0 0 11\n";
    // Keep the same two output rows while exercising in-scan cancellation polls.
    rows += QByteArray("13 0 0 11\n").repeated(count - 4);
    QByteArray mask((count + 7) / 8, '\0');
    mask[0] = 2;
    const auto original = header + rows;
    const auto sha = QCryptographicHash::hash(original, QCryptographicHash::Sha256).toHex();
    if (!put(source, original)) return 2;
    for (int stop : {10, 25, 40, 59, 78, -1, 0}) {
        if (!scan && stop > 0 && stop < 59) continue;
        QTemporaryDir txn(root.filePath("cloud-crop-XXXXXX"));
        QTemporaryDir spool(root.filePath("cloud-crop-spool-XXXXXX"));
        if (!txn.isValid() || !spool.isValid() || QFileInfo::exists(destination)
            || !put(txn.filePath("mask.bits"), mask)) return 3;
        Request request;
        request.source = source;
        request.ownedSpool = spool.path();
        request.maskBits = count;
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
        if (get(source) != original || get(txn.filePath("mask.bits")) != mask) return 4;
        if (stop) {
            if (result.ok || !result.manifest.isEmpty() || QFileInfo::exists(destination)
                || QFileInfo::exists(txn.filePath("tiles/crop.json"))) return 5;
            if (stop > 0 && (!result.cancelled || last < stop || last == 100)) return 6;
            if (stop > 0 && stop < 59 && last >= 59) return 11;
            if (stop < 0 && (result.cancelled || result.error != changed())) return 7;
            continue;
        }
        if (!result.ok || result.cancelled || last != 100 || result.manifest["keptPoints"].toInt() != 2
            || result.manifest["sourceSha256"].toString() != QString::fromLatin1(sha)
            || !publishDirectory(QDir(txn.path()), destination)) return 8;
        auto expected = header;
        expected.replace("vertex " + QByteArray::number(count), "vertex 2");
        if (get(QDir(destination).filePath("crop.ply")) != expected + "10 0 0 9\n11 0 0 8\n") return 9;
    }
    return get(source) == original ? 0 : 10;
}
