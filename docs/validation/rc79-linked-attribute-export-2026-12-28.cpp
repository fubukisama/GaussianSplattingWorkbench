// Synthetic QA only. Operate on two CSVs in the driver's fresh temporary folder.
#include "RecoveryStore.h"
#include "TextPointImport.h"
#include "WorkspaceDocument.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <cstdio>

using namespace gsw;

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc != 2) return 2;
    const QDir dir(app.arguments()[1]);
    const auto legacy = dir.filePath("legacy.gsw");
    const auto copy = dir.filePath("copy.gsw");
    const auto edited = dir.filePath("edited.gsw");
    const auto root = WorkspaceDocument::projectDataRootForFile(legacy);
    QString error;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d %s\n", __LINE__, qPrintable(error)); return 3; } } while (false)
    CHECK(!QFileInfo::exists(legacy) && !QFileInfo::exists(copy) && !QFileInfo::exists(edited));
    CHECK(dir.mkdir(root));
    WorkspaceDocument doc;
    CHECK(doc.create(root, &error));
    for (const auto &name : QStringList{"first.csv", "second.csv"}) {
        const auto p = textpoints::inspect(dir.filePath(name));
        CHECK(p.error.isEmpty() && p.width == 9);
        auto m = p.suggested;
        m.color = textpoints::ColorScale::Word;
        m.colorValidityColumn = 6;
        m.col[6] = 7;
        m.intensityValidityColumn = 8;
        auto result = textpoints::convert(p, m, root);
        error = result.error;
        CHECK(result.stage && doc.adoptTextPointCloud(result.path, result.metadata, true, true, &error));
        result.stage->setAutoRemove(false);
    }
    CHECK(doc.saveManifest(legacy, &error));
    RecoveryStore store(dir.filePath("history-work"));
    const auto old = store.createProjectSnapshot(doc.recoveryManifestJson(), legacy, root, 20, &error);
    CHECK(old && QFile::copy(old->snapshotPath, dir.filePath("legacy.snapshot.json")));
    WorkspaceDocument linked;
    CHECK(linked.load(legacy, &error) && linked.keepsLegacyGswOnSave());
    const auto layers = linked.sceneObjects();
    CHECK(layers.size() == 2 && layers.back().vertexCount >= 10);
    CHECK(QFile::copy(layers.front().path, dir.filePath("first.ply")));
    CHECK(QFile::copy(layers.back().path, dir.filePath("second.ply")));
    CHECK(linked.save(copy, &error));
    WorkspaceDocument saved;
    CHECK(saved.load(copy, &error) && !saved.keepsLegacyGswOnSave());
    const auto target = saved.sceneObjects().back();
    CHECK(target.id == layers.back().id && target.textCloud == layers.back().textCloud);
    const QFileInfo info(target.path);
    QBitArray bits(target.vertexCount);
    bits.setBit(1);
    bits.setBit(8);
    const ScenePointEditSnapshot change{target.id, target.path, bits, info.size(), info.lastModified().toMSecsSinceEpoch()};
    CHECK(saved.saveWithScenePointEdits({change}, [&]{return saved.save(edited, &error);}, &error));
    WorkspaceDocument reopened;
    CHECK(reopened.load(edited, &error));
    const auto after = reopened.sceneObjects().back();
    CHECK(after.id == target.id && after.savedDeletion == bits);
    const auto snapshot = store.createProjectSnapshot(reopened.recoveryManifestJson(), edited,
                                                       reopened.rootPath(), 20, &error);
    CHECK(snapshot && QFile::copy(snapshot->snapshotPath, dir.filePath("edited.snapshot.json")));
    CHECK(QFile::copy(QDir(reopened.rootPath()).filePath(pointEdits::relativeFile(after.pointEditKey)),
                      dir.filePath("selected.bin")));
    std::puts(QJsonDocument(QJsonObject{{"layer", target.id}, {"history", old->snapshotId},
        {"edited", snapshot->snapshotId}, {"key", after.pointEditKey}}).toJson(QJsonDocument::Compact).constData());
}
