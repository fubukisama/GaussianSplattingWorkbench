// SPDX-License-Identifier: MIT
// Cloud QA only. Supply the two pinned synthetic E57s, never user projects.
// Build once per tree. The RC82 control writes two newly named reproductions
// in an empty test directory for the candidate to reopen, without patching ZIPs.
#include "E57Import.h"
#include "ModelExport.h"
#include "PlyPointCloudLoader.h"
#include "WorkspaceDocument.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSet>
#include <QTemporaryDir>
#include <QtEndian>
#include <bit>
#include <cstdio>

using namespace gsw;

namespace {
QString error;
#define CHECK(x) do { if (!(x)) { qCritical() << __LINE__ << #x << error; return false; } } while (false)

QByteArray data(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
QByteArray sha(const QString &path) {
    return QCryptographicHash::hash(data(path), QCryptographicHash::Sha256).toHex();
}
QByteArray body(const QString &path) {
    const auto bytes = data(path);
    const auto end = bytes.indexOf("end_header\n");
    return end < 0 ? QByteArray() : bytes.mid(end + 11);
}

const QByteArray inputSha[] = {
    "bef796008f53ed62ea5d7330286f7a9ea415734523838388a93d5b08363bb69d",
    "a9c8555d074b7d7d5fb95b3568b927de41f07d14eece74d9ea01c9adbe3916ae"
};
// RC86 independently decoded every row of these five working files.
const QList<QByteArray> expected[] = {
    {"4f31fc08d6f16a4a3a631642abb7aab2152c58c6a0dce2063c9b9aa72e8dbaa1",
     "a1f4962c71650dea0419a2b2c54c4bf71e3782045c7a61e0402eaa8554a7270c",
     "c18fee57178293eca92cb07780836d020c47a93d0bb9da7ade9359c4a4ff2f28"},
    {"abd6199410bfe51eacabcdb7f69ffa717f669353e47c445eb1ad0952826bf01b",
     "2bd3c26b135e3fc5179ccc302d5db3fd218a1ac53f337702fc8fa25e5820e993"}
};
bool layersMatch(const WorkspaceDocument &d, const QList<SceneObject> &layers, int fixture) {
    auto now = d.sceneObjects();
    CHECK(now.size() == expected[fixture].size() && now.size() == layers.size());
    CHECK(d.activeSceneId() == layers[1].id && d.scenePath() == now[1].path);
    QSet<QString> ids, guids, paths;
    for (int i = 0; i < now.size(); ++i) {
        const auto &o = now[i];
        CHECK(o.id == layers[i].id && !o.id.isEmpty() && o.e57Station == layers[i].e57Station);
        CHECK(o.e57Station["index"].toInt() == i+1 && o.vertexCount == layers[i].vertexCount);
        CHECK(o.visible == (i != 0) && o.intensityView == (i == 0));
        CHECK(o.hasPointIntensity() == (i < 2));
        CHECK(o.translation.isNull() && o.rotation.isIdentity() && o.scale == QVector3D(1,1,1));
        CHECK(sha(o.path) == expected[fixture][i]);
        CHECK(o.path.startsWith(d.rootPath() + "/"));
        ids.insert(o.id);
        guids.insert(o.e57Station["guid"].toString());
        paths.insert(o.path);
        auto points = PlyPointCloudLoader::load(o.path);
        error = points.error;
        CHECK(points.isValid() && points.sourceVertexCount == o.vertexCount);
        CHECK(points.coordinates.unitDeclared && points.coordinates.unit == SceneLengthUnit::Metres);
        CHECK(points.coordinates.sourceUsesFloat64);
    }
    CHECK(!guids.contains("") && ids.size() == now.size() && paths.size() == now.size() && guids.size() == now.size());
    return true;
}

// Keep a valid black point with zero intensity, and both nonzero and zero
// placeholders. Drop one valid intensity per station. Station 3 has no channels.
bool edited(QDir dir, WorkspaceDocument &doc, const QList<SceneObject> &original, QJsonObject &row) {
    const auto pack = dir.filePath("edited.gsw");
    QList<ScenePointEditSnapshot> edits;
    const auto current = doc.sceneObjects();
    for (int i = 0; i < 2; ++i) {
        const auto &o = current[i];
        const QFileInfo file(o.path);
        QBitArray deleted(o.vertexCount);
        deleted.setBit(i == 0 ? 2 : 0);
        edits.append({o.id, o.path, deleted, file.size(), file.lastModified().toMSecsSinceEpoch()});
    }
    const auto save = [&]{ return doc.save(pack, &error); };
    doc.setPackageProgress([](qint64, qint64){ return false; });
    CHECK(!doc.saveWithScenePointEdits(edits, save, &error) && !QFile::exists(pack) && !doc.hasSavedPointEdits());
    doc.setPackageProgress({});
    CHECK(doc.saveWithScenePointEdits(edits, save, &error) && doc.hasSavedPointEdits());
    const auto moved = dir.filePath("移動 2.gsw");
    const auto saved = sha(pack);
    CHECK(QFile::rename(pack, moved) && dir.rename("移動", "held"));
    WorkspaceDocument reopened;
    CHECK(reopened.load(moved, &error) && layersMatch(reopened, original, 0));
    CHECK(reopened.rootPath() != doc.rootPath());
    WorkspaceDocument extracted;
    CHECK(dir.mkdir("exports") && extracted.create(dir.filePath("exports"), &error));
    const auto layers = reopened.sceneObjects();
    QJsonArray exported;
    for (int i = 0; i < 3; ++i) {
        const auto &o = layers[i];
        if (i < 2) {
            CHECK(o.savedDeletion == edits[i].deleted);
            CHECK(pointEdits::boundSourceSha256(reopened.rootPath(), o.pointEditKey, o.vertexCount)
                  == QString::fromLatin1(expected[0][i]));
        } else CHECK(o.savedDeletion.isEmpty() && o.pointEditKey.isEmpty());
        ModelExportOptions opt;
        opt.sourcePath = o.path;
        opt.destinationPath = QDir(extracted.rootPath()).filePath(QString::number(i) + ".ply");
        opt.deletedVertices = o.savedDeletion;
        opt.surveySource = o.e57Station;
        const auto result = exportModelFile(opt);
        error = result.error;
        CHECK(result.success && !result.cancelled && sha(o.path) == expected[0][i]);
        const int stride = i == 0 ? 62 : i == 1 ? 34 : 24;
        const auto src = body(o.path);
        CHECK(src.size() == stride * o.vertexCount);
        const auto kept = body(opt.destinationPath);
        CHECK(kept == (i == 0 ? src.left(2*stride)+src.right(stride) : i == 1 ? src.mid(stride) : src));
        if (!i) {
            auto dbl = [&](int at) { return std::bit_cast<double>(qFromLittleEndian<quint64>(kept.constData()+at)); };
            CHECK(kept.mid(24,27) == QByteArray(27,0) && kept[51] == 1);
            CHECK(dbl(52) == 0 && kept[60] == 1 && kept[61] == 1);
            CHECK(dbl(62) == 650000.12500001 && dbl(70) == -4500000.2500001 && dbl(78) == 1.00000000004);
            CHECK(dbl(89) == 65535 && dbl(97) == 444 && dbl(105) == 333 && kept[113] == 0);
            CHECK(dbl(114) == 511 && kept[122] == 0 && kept[123] == 0);
            CHECK(dbl(176) == 0 && kept[184] == 0 && kept[185] == 0);
        }
        CHECK(i ? extracted.addScenePath(opt.destinationPath, &error) : extracted.setScenePath(opt.destinationPath, &error));
        auto m = o.e57Station;
        m["pointCount"] = kept.size() / stride;
        m["validIntensityCount"] = i == 0 ? 1 : i == 1 ? 2 : 0;
        const auto actual = extracted.sceneObjects().last();
        CHECK(actual.e57Station == m && actual.intensityView == (i == 1));
        exported.append(QJsonObject{{"kept", m["pointCount"]}, {"valid_i", m["validIntensityCount"]},
                                    {"sha256", QString::fromLatin1(sha(actual.path))}});
    }
    CHECK(sha(moved) == saved);
    row["export"] = exported;
    row["cancel_then_retry"] = true;
    return true;
}

// A legitimate pre-rgbMaximum station is still usable. A standalone PLY
// without any annotation remains an ordinary cloud. It cannot stand in for
// the archived station at the same path in a project.
bool compatibility(const QDir &dir, const SceneObject &layer, bool baseline, QJsonObject &row) {
    CHECK(dir.mkdir("legacy"));
    QDir old(dir.filePath("legacy"));
    const auto station = old.filePath("old.ply"), plain = old.filePath("plain.ply");
    QByteArray raw = data(layer.path);
    const QByteArray marker = "comment gsw_e57_station ";
    const auto start = raw.indexOf(marker), end = raw.indexOf('\n', start);
    CHECK(start >= 0 && end > start);
    auto meta = layer.e57Station;
    CHECK(meta["rgbMaximum"].toInt() == 65535);
    meta.remove("rgbMaximum");
    auto write = [](const QString &path, const QByteArray &bytes) {
        QFile out(path);
        return out.open(QIODevice::WriteOnly | QIODevice::NewOnly) && out.write(bytes) == bytes.size() && out.flush();
    };
    raw.remove(start, end + 1 - start);
    CHECK(write(plain, raw));
    raw.insert(start, marker + QJsonDocument(meta).toJson(QJsonDocument::Compact).toBase64() + '\n');
    CHECK(write(station, raw));
    const auto archive = dir.filePath("legacy.gsw");
    const auto link = dir.filePath("legacy.gsw.json");
    WorkspaceDocument d, restored, other;
    CHECK(d.create(old.path(), &error) && d.setScenePath(station, &error));
    CHECK(d.sceneObjects()[0].e57Station == meta && d.saveManifest(link, &error) && d.save(archive, &error));
    CHECK(restored.load(archive, &error) && restored.sceneObjects()[0].e57Station == meta);
    CHECK(other.create(old.path(), &error) && other.setScenePath(plain, &error) && other.sceneObjects()[0].e57Station.isEmpty());
    CHECK(QFile::rename(station, station+".held") && QFile::copy(plain, station));
    const auto previous = restored.sceneCollectionJson();
    const bool borrowed = restored.load(link, &error);
    CHECK(borrowed == baseline);
    if (!borrowed) CHECK(restored.sceneCollectionJson() == previous && error.contains(station));
    CHECK(QFile::rename(station, station+".ordinary") && QFile::rename(station+".held", station));
    CHECK(restored.load(link, &error) && restored.sceneObjects()[0].e57Station == meta);
    CHECK(body(plain) == body(station) && body(station) == body(layer.path));
    row["old_optional_rgb_scale_absent"] = true;
    row["untagged_ply_bound_to_station"] = borrowed;
    return true;
}

bool exercise(const QString &fixture, int n, bool baseline, const QDir &handoff, QJsonArray &report) {
    QTemporaryDir temp;
    QDir dir(temp.path());
    CHECK(temp.isValid() && dir.mkpath("linked/work") && dir.mkdir("sessions"));
    CHECK(qputenv("GSW_UNTITLED_ROOT", dir.filePath("sessions").toUtf8()));
    const auto input = dir.filePath(n ? "測量.e57" : "站点 3.e57");
    CHECK(sha(fixture) == inputSha[n] && QFile::copy(fixture, input));
    QList<SceneObject> original;
    {
        WorkspaceDocument d;
        CHECK(d.createUntitled(dir.filePath("linked/work"), "Stations", &error));
        auto scan = readE57Stations(input, d.rootPath());
        error = scan.error;
        CHECK(scan.stage && !scan.cancelled && d.adoptE57Stations(scan.layers, false, true, &error));
        scan.stage->setAutoRemove(false);
        CHECK(sha(input) == inputSha[n]);
        original = d.sceneObjects();
        CHECK(original.size() == expected[n].size() && original[0].id == d.activeSceneId());
        if (!n) CHECK(original[0].e57Station["name"] == original[1].e57Station["name"] &&
                      !original[0].intensityView && original[1].intensityView);
        else CHECK(original[0].vertexCount == 1617 && original[1].vertexCount == 1617);
        CHECK(d.activateSceneObject(original[1].id) && d.setPointIntensityView(original[0].id, true)
              && d.setPointIntensityView(original[1].id, false) && d.setSceneObjectVisibility({original[0].id}, false));
        CHECK(layersMatch(d, original, n));
        CHECK(d.saveManifest(dir.filePath("linked/scan.gsw.json"), &error));
    }
    CHECK(dir.rename("linked", "移動") && QFile::rename(input, input+".archive"));
    const auto manifest = dir.filePath("移動/scan.gsw.json");
    const auto manifestHash = sha(manifest);
    WorkspaceDocument linked;
    CHECK(linked.load(manifest, &error) && layersMatch(linked, original, n));
    const auto now = linked.sceneObjects();
    const auto first = now[0].path;
    CHECK(first != original[0].path && !QFile::exists(original[0].path));

    // A missing or swapped inactive station must also be checked. No search
    // for nearby substitutes, no mutation of the current or archived project.
    const auto archive = handoff.filePath(QString::number(n)+".gsw");
    const auto good = handoff.filePath(QString::number(n)+"-good.gsw");
    if (baseline) {
        WorkspaceDocument d;
        CHECK(!QFile::exists(good) && d.load(manifest, &error) && d.save(good, &error));
    }
    const auto goodSha = sha(good);
    WorkspaceDocument active;
    CHECK(active.load(good, &error));
    CHECK(layersMatch(active, active.sceneObjects(), n));
    for (int i = 0; i < original.size(); ++i) CHECK(active.sceneObjects()[i].e57Station == original[i].e57Station);
    const auto before = active.sceneCollectionJson();
    const auto oldRoot = active.rootPath();
    const auto preserved = [&] {
        return active.sceneCollectionJson() == before && active.rootPath() == oldRoot &&
               active.projectFilePath() == good && sha(good) == goodSha;
    };
    const auto retry = dir.filePath("retry.gsw");
    CHECK(QFile::rename(first, first+".original"));
    error.clear();
    WorkspaceDocument missing;
    const bool loadedMissing = missing.load(manifest, &error);
    CHECK(loadedMissing == baseline);
    if (!baseline) CHECK(error.contains(first) && !missing.hasProject());
    CHECK(!linked.save(retry, &error) && !QFile::exists(retry));
    CHECK(QFile::copy(now[1].path, first) && sha(first) == expected[n][1]);
    error.clear();
    const bool loadedConflict = active.load(manifest, &error);
    CHECK(loadedConflict == baseline);
    bool packed = false, refusedOld = false;
    if (baseline) {
        CHECK(!QFile::exists(archive));
        packed = active.save(archive, &error);
        CHECK(packed);
        WorkspaceDocument wrong;
        CHECK(wrong.load(archive, &error));
        const auto bad = wrong.sceneObjects()[0];
        CHECK(bad.e57Station == original[0].e57Station && sha(bad.path) == expected[n][1]);
        WorkspaceDocument raw;
        CHECK(raw.create(dir.path(), &error) && raw.setScenePath(bad.path, &error));
        CHECK(raw.sceneObjects()[0].e57Station == original[1].e57Station);
        WorkspaceDocument inMemory;
        CHECK(linked.save(dir.filePath("late.gsw"), &error));
        CHECK(inMemory.load(dir.filePath("late.gsw"), &error));
        const auto late = inMemory.sceneObjects()[0];
        CHECK(late.e57Station == original[0].e57Station && sha(late.path) == expected[n][1]);
    } else {
        CHECK(error.contains(first) && preserved());
        const auto oldSha = sha(archive);
        CHECK(QFile::exists(archive));
        refusedOld = !active.load(archive, &error);
        CHECK(refusedOld && preserved() && sha(archive) == oldSha);
        packed = linked.save(retry, &error);
        CHECK(!packed && error.contains(first) && !QFile::exists(retry));
        CHECK(!linked.saveManifest({}, &error) && sha(manifest) == manifestHash);
        const auto live = active.sceneObjects();
        CHECK(QFile::rename(live[0].path, live[0].path+".original") && QFile::copy(live[1].path, live[0].path));
        CHECK(!active.save({}, &error) && preserved());
        CHECK(QFile::rename(live[0].path, live[0].path+".wrong") && QFile::rename(live[0].path+".original", live[0].path));
    }
    CHECK(sha(first) == expected[n][1] && sha(first+".original") == expected[n][0]);
    CHECK(QFile::rename(first, first+".wrong") && QFile::rename(first+".original", first));
    CHECK(sha(manifest) == manifestHash && linked.load(manifest, &error) && layersMatch(linked, original, n));
    WorkspaceDocument copy;
    CHECK(copy.load(manifest, &error) && copy.save(retry, &error));
    WorkspaceDocument reopened;
    CHECK(reopened.load(retry, &error) && layersMatch(reopened, original, n));
    QJsonObject row{{"source_sha256", QString::fromLatin1(inputSha[n])}, {"stations", int(now.size())},
                    {"conflict", n ? "equal_count" : "same_name"}, {"missing_opened", loadedMissing},
                    {"swapped_opened", loadedConflict}, {"swapped_packed", packed},
                    {"old_bad_package_rejected", refusedOld}, {"retry", true}};
    if (!n) CHECK(compatibility(dir, now[0], baseline, row) && edited(dir, linked, original, row));
    CHECK(sha(input+".archive") == inputSha[n] && sha(fixture) == inputSha[n]);
    report.append(row);
    return true;
}
} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() != 5 || (args[1] != "rc82" && args[1] != "candidate")) return 2;
    const bool baseline = args[1] == "rc82";
    QDir handoff(QFileInfo(args[4]).absoluteFilePath());
    if (!handoff.exists() || (baseline && !handoff.isEmpty())) return 2;
    QJsonArray report;
    for (int n = 0; n < 2; ++n)
        if (!exercise(args[n+2], n, baseline, handoff, report)) return 1;
    std::puts(QJsonDocument(report).toJson(QJsonDocument::Compact).constData());
}
