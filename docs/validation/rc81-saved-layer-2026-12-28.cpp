// Read the two portable projects created by the RC79 synthetic driver.
#include "PlyPointCloudLoader.h"
#include "SceneEditModel.h"
#include "WorkspaceDocument.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <cstdio>

using namespace gsw;

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc != 3) return 2;
    WorkspaceDocument doc;
    QString error;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d %s\n", __LINE__, qPrintable(error)); return 3; } } while (false)
    CHECK(doc.savedTextLayerReference({}, {}, {}).isEmpty());
    CHECK(doc.load(app.arguments()[1], &error) && !doc.isModified());
    const auto layers = doc.sceneObjects();
    CHECK(layers.size() == 2 && layers.last().id == app.arguments()[2]);
    const auto &layer = layers.last();
    CHECK(layer.id == doc.activeSceneId() && layer.vertexCount == 10);
    const auto cloud = PlyPointCloudLoader::load(layer.path);
    CHECK(cloud.isValid() && !cloud.hasMesh() && !cloud.hasGaussianAttributes && !cloud.hasSurfelAttributes);
    CHECK(cloud.coordinates.unitDeclared && cloud.coordinates.unit == SceneLengthUnit::Millimetres);
    CHECK(!cloud.coordinates.hasUnitConflict());
    SceneEditModel edits;
    edits.reset(layer.vertexCount);
    CHECK(edits.restoreProjectDeletion(layer.savedDeletion));
    const auto reference = [&] {
        return doc.savedTextLayerReference(layer.id, layer.path, edits.deletedBits());
    };
    const auto key = reference();
    CHECK(!key.isEmpty() && !edits.hasUnsavedChanges());
    CHECK(doc.savedTextLayerReference(layers.first().id, layer.path, edits.deletedBits()).isEmpty());
    CHECK(doc.savedTextLayerReference(layer.id, layers.first().path, edits.deletedBits()).isEmpty());
    CHECK(doc.savedTextLayerReference(layer.id, layer.path, QBitArray(9)).isEmpty());
    CHECK(doc.savedTextLayerReference(layer.id, layer.path, layer.savedDeletion) == key);
    edits.applySelection({3}, SelectionOperation::Replace);
    CHECK(edits.deleteSelection() == 1 && edits.hasUnsavedChanges() && reference().isEmpty());
    edits.markExported();
    CHECK(!edits.hasUnsavedChanges() && reference().isEmpty());
    edits.discardProjectChanges();
    CHECK(reference() == key && !doc.isModified());
    CHECK(doc.setSceneObjectVisibility({layers.first().id}, !layers.first().visible));
    CHECK(doc.isModified() && reference().isEmpty());
    std::puts(QJsonDocument(QJsonObject{{"reference", key},
        {"deleted", edits.deletedCount()}}).toJson(QJsonDocument::Compact).constData());
}
