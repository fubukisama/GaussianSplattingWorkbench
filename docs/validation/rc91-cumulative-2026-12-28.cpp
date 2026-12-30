// SPDX-License-Identifier: MIT
// Run only via the adjacent synthetic driver. All station work is in a fresh session.
#include "WorkspaceDocument.h"
#include "E57Import.h"
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <cstdio>

using namespace gsw;

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc != 4) return 2;
    const auto args = app.arguments();
    const QString project = args[1], scan = args[2], output = args[3];
    QTemporaryDir sessions;
    if (!sessions.isValid() || !qputenv("GSW_UNTITLED_ROOT", sessions.path().toUtf8()) ||
        QFileInfo::exists(output) || QFileInfo(output).isSymLink() || !output.endsWith(".gsw")) return 2;
    WorkspaceDocument doc;
    QString err;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d %s\n", __LINE__, qPrintable(err)); return 3; } } while (false)
    CHECK(doc.load(project, &err));
    const auto initial = doc.sceneObjects();
    CHECK(initial.size() == 2 && initial.last().savedDeletion.count(true) == 2);
    const auto ref = [](const WorkspaceDocument &d) {
        const auto layer = d.sceneObjects().at(1);
        return d.savedTextLayerReference(layer.id, layer.path, layer.savedDeletion);
    };
    const auto oldKey = ref(doc);
    CHECK(!oldKey.isEmpty());
    auto stations = readE57Stations(scan, doc.rootPath());
    CHECK(stations.stage && stations.layers.size() == 3 && !stations.cancelled);
    CHECK(doc.adoptE57Stations(stations.layers, true, false, &err));
    stations.stage->setAutoRemove(false);
    const auto layers = doc.sceneObjects();
    CHECK(layers.size() == 5 && doc.activeSceneId() == initial.last().id);
    CHECK(doc.setSceneObjectVisibility({layers[2].id}, false));
    CHECK(doc.isModified() && ref(doc).isEmpty());
    const auto first = layers[2].path, second = layers[3].path;
    CHECK(first.startsWith(sessions.path() + "/") && second.startsWith(sessions.path() + "/"));
    CHECK(layers[2].e57Station["name"] == layers[3].e57Station["name"]);
    const auto state = doc.sceneCollectionJson();
    const auto unchanged = [&] {
        return doc.sceneCollectionJson() == state && doc.projectFilePath() == project &&
               ref(doc).isEmpty() && !QFile::exists(output);
    };
    CHECK(QFile::rename(first, first + ".held"));
    CHECK(!doc.save(output, &err) && err.contains(first) && unchanged());
    CHECK(QFile::copy(second, first));
    CHECK(!doc.save(output, &err) && err.contains(first) && unchanged());
    CHECK(QFile::rename(first, first + ".other") && QFile::rename(first + ".held", first));
    // Move the spare into this temporary session outside the project data before saving.
    CHECK(QFile::rename(first + ".other", sessions.filePath("spare.ply")));
    doc.setPackageProgress([](qint64, qint64){ return false; });
    CHECK(!doc.save(output, &err) && unchanged());
    doc.setPackageProgress({});
    CHECK(doc.save(output, &err));
    const auto key = ref(doc);
    CHECK(!key.isEmpty() && key != oldKey);
    WorkspaceDocument saved;
    CHECK(saved.load(output, &err) && saved.sceneObjects().size() == 5 && ref(saved) == key);
    const auto finalLayers = saved.sceneObjects();
    CHECK(!finalLayers[2].visible && finalLayers[1].savedDeletion == initial.last().savedDeletion);
    for (int i = 0; i < 5; ++i) {
        CHECK(layers[i].id == finalLayers[i].id && layers[i].e57Station == finalLayers[i].e57Station);
        CHECK(layers[i].textCloud == finalLayers[i].textCloud);
    }
    std::puts(QJsonDocument(QJsonObject{{"old", oldKey}, {"new", key}}).toJson(QJsonDocument::Compact).constData());
}
