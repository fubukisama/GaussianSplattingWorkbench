// Synthetic format-8 verification only. Use the paired Python runner in a fresh directory.
#include "LasPointProcess.h"
#include "PlyPointCloudLoader.h"
#include <laszip_api.h>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <cstdio>

using namespace gsw;

static int result(const QJsonObject &obj, int status = 0) {
    puts(QJsonDocument(obj).toJson(QJsonDocument::Compact).constData());
    return status;
}

static QJsonArray triple(const SceneCoordinate3D &v) {
    return {v.x, v.y, v.z};
}

// Build the LAZ twin with the vendor API directly, outside the Workbench writer.
// Input here is only the runner's locally generated, uncompressed six-point LAS.
static int twin(const QString &src, const QString &dest) {
    if (QFileInfo::exists(dest) || QFileInfo(dest).isSymLink()) return 4;
    QTemporaryDir tmp(QFileInfo(dest).dir().filePath("pack-XXXXXX"));
    if (!tmp.isValid()) return 5;
    const QString staged = tmp.filePath("test.laz");
    laszip_POINTER r = nullptr, w = nullptr;
    laszip_header_struct *h = nullptr;
    laszip_point_struct *point = nullptr;
    laszip_BOOL compressed = 0;
    laszip_U8 major, minor;
    laszip_U16 revision;
    laszip_U32 build;
    if (laszip_get_version(&major, &minor, &revision, &build) ||
        laszip_create(&r) || laszip_create(&w) ||
        laszip_open_reader(r, QFile::encodeName(src).constData(), &compressed) || compressed ||
        laszip_get_header_pointer(r, &h) || h->point_data_format != 8 ||
        h->extended_number_of_point_records != 6 || laszip_get_point_pointer(r, &point) ||
        laszip_set_header(w, h) || laszip_request_native_extension(w, 1) ||
        laszip_open_writer(w, QFile::encodeName(staged).constData(), 1)) return 6;
    for (int i = 0; i < 6; ++i) {
        if (laszip_read_point(r) || laszip_set_point(w, point) ||
            laszip_write_point(w) || laszip_update_inventory(w)) return 7;
    }
    if (laszip_close_writer(w) || laszip_close_reader(r) ||
        laszip_destroy(w) || laszip_destroy(r) || !QFile::rename(staged, dest)) return 8;
    return result({{"laszip", QJsonArray{major, minor, revision, int(build)}}});
}

static int inspect(const QString &src, const QString &dest, bool checks) {
    if (QFileInfo::exists(dest) || QFileInfo(dest).isSymLink()) return 4;
    const QString root = QFileInfo(dest).absolutePath();
    const QString lang = "en_US";
    const auto data = lidar::importIsolated(src, root, lang, {});
    if (!data.ok)
        return result({{"refused", !data.cancelled && !data.error.isEmpty() &&
                                    !data.stage && data.path.isEmpty()},
                       {"message", data.error}}, 2);
    const auto cloud = PlyPointCloudLoader::load(data.path);
    const auto &c = cloud.coordinates;
    if (!cloud.isValid() || !c.valid || cloud.vertices.size() != 6 ||
        cloud.sourcePositions.size() != 6 || cloud.sourceVertexCount != 6)
        return result({{"loader", cloud.error}}, 9);
    QJsonArray mapped;
    for (int i = 0; i < 6; ++i) {
        const auto p = cloud.sourcePositions[i].toVector3D();
        const auto &v = cloud.vertices[i];
        if (v.sourceIndex != unsigned(i) || v.x != p.x() || v.y != p.y() || v.z != p.z()) return 10;
        mapped.append(QJsonArray{p.x(), p.y(), p.z(), triple(c.globalFromLocal(p))});
    }
    QTemporaryDir out(QDir(root).filePath("result-XXXXXX"));
    if (!out.isValid()) return 11;
    auto save = [&](const QJsonObject &m, const QString &path, const lidar::Progress &stop = {}) {
        return lidar::exportIsolatedSnapshot(data.path, m, path, false, {}, lang, stop);
    };
    if (checks) {
        const auto aborted = lidar::importIsolated(src, root, lang, [](int v){ return v == 100; });
        if (aborted.ok || !aborted.cancelled || aborted.stage || !aborted.path.isEmpty()) return 12;
        const auto existing = out.filePath("protected.las");
        const QByteArray sentinel("previous synthetic result");
        QFile old(existing);
        if (!old.open(QIODevice::WriteOnly | QIODevice::NewOnly) ||
            old.write(sentinel) != sentinel.size()) return 13;
        old.close();
        auto intact = [&]() {
            QFile f(existing);
            return f.open(QIODevice::ReadOnly) && f.readAll() == sentinel;
        };
        for (const auto *key : {"sourceSha256", "workingSha256"}) {
            auto stale = data.metadata;
            stale[key] = QString(64, '0');
            const auto mismatch = save(stale, existing);
            if (mismatch.ok || mismatch.cancelled || mismatch.error.isEmpty() || !intact()) return 14;
        }
        const auto cancelled = save(data.metadata, existing, [](int v){ return v == 100; });
        if (cancelled.ok || !cancelled.cancelled || !intact()) return 15;
        for (const auto &path : {data.path, lidar::companion(data.path)}) {
            if (save(data.metadata, path).ok) return 16;
        }
    }
    const auto exported = save(data.metadata, out.filePath("back.las"));
    if (!exported.ok) return result({{"export", exported.error}}, 17);
    if (!QFile::copy(data.path, out.filePath("work.ply")) ||
        !QFile::copy(lidar::companion(data.path), out.filePath("source.lasblob")) ||
        !QDir().rename(out.path(), dest)) return 18;
    out.setAutoRemove(false);
    return result({{"metadata", data.metadata}, {"usesDouble", c.sourceUsesFloat64},
                   {"unitDeclared", c.unitDeclared}, {"autoShift", c.automaticDisplayShift},
                   {"shift", triple(c.displayShift)}, {"scale", c.displayScale},
                   {"min", triple(c.globalMinimum)}, {"max", triple(c.globalMaximum)},
                   {"points", mapped}, {"guards", checks}});
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const auto a = app.arguments();
    if (a.size() == 3 && a[1] == "--internal-las-transaction") return lidar::workerMain(a[2]);
    if (a.size() != 4 || !QDir::isAbsolutePath(a[2]) || !QDir::isAbsolutePath(a[3])) return 3;
    if (a[1] == "pack") return twin(a[2], a[3]);
    if (a[1] == "inspect" || a[1] == "guards") return inspect(a[2], a[3], a[1] == "guards");
    return 3;
}
