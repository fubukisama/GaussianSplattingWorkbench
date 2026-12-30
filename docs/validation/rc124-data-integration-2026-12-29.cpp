// RC124 synthetic check. Invoke through the paired Python script.
// Link against the same export objects as the QtCore model_export target.
#include "ModelExport.h"
#include "PlyPointCloudLoader.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <cstdio>

static QByteArray readFile(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

static bool createFile(const QString &path, const QByteArray &bytes) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::NewOnly)
        && file.write(bytes) == bytes.size() && file.flush();
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    using namespace gsw;
    if (argc != 3) return 2;
    const QString source = app.arguments()[1];
    const QDir out(app.arguments()[2]);
    if (!QDir().mkdir(out.absolutePath())) return 3;
    const QFileInfo fi(source);
    const QString side = fi.dir().filePath(fi.completeBaseName() + ".prj");
    const auto bytes = readFile(source), projection = readFile(side);
    const auto cloud = PlyPointCloudLoader::load(source);
    if (bytes.isEmpty() || projection.isEmpty() || !cloud.isValid() || cloud.hasGaussianAttributes
        || cloud.sourceVertexCount != 5 || !cloud.coordinates.unitDeclared
        || cloud.coordinates.unit != SceneLengthUnit::Metres
        || cloud.coordinates.coordinateReferenceSystem != QString::fromUtf8(projection).simplified()) return 4;

    ModelExportOptions o;
    o.sourcePath = source;
    o.coordinates = cloud.coordinates;
    o.recordedRepresentation = QStringLiteral("point_cloud");
    o.applyTransform = true;
    o.pivot = {650000.125, 4500000.25, 0};
    o.transform.translation = {.5F, -.25F, 1};
    o.transform.scale = {2, 2, 2};
    o.sceneUnitDeclared = true;
    o.sceneUnit = SceneLengthUnit::Metres;
    o.deletedVertices = QBitArray(5);
    o.deletedVertices.setBit(1); // drop the first of two coincident survey rows

    const QByteArray previous("previous");
    o.destinationPath = out.filePath("protected.ply");
    const auto conflict = out.filePath("protected.prj");
    if (!createFile(o.destinationPath, previous) || !createFile(conflict, projection)) return 5;
    const auto refused = exportModelFile(o);
    if (refused.success || refused.cancelled || refused.error.isEmpty()
        || readFile(conflict) != projection || readFile(o.destinationPath) != previous) return 6;

    o.destinationPath = out.filePath("scene.ply");
    if (!createFile(o.destinationPath, previous)) return 7;
    int stopped = -1;
    o.progress = [&](int n) { stopped = n; return n >= 99; };
    const auto cancel = exportModelFile(o);
    if (cancel.success || !cancel.cancelled || stopped != 99 || readFile(o.destinationPath) != previous
        || readFile(source) != bytes || readFile(side) != projection) return 8;
    o.progress = {};
    const auto saved = exportModelFile(o);
    if (!saved.success || saved.cancelled || QFileInfo::exists(out.filePath("scene.prj"))) return 9;
    const auto result = PlyPointCloudLoader::load(o.destinationPath);
    if (!result.isValid() || result.hasGaussianAttributes || result.sourceVertexCount != 4
        || !result.coordinates.unitDeclared || result.coordinates.unit != SceneLengthUnit::Metres
        || !result.coordinates.coordinateReferenceSystem.isEmpty()) return 10;

    QJsonArray rows;
    PlyGeometryVisitor visitor;
    visitor.includeSourceScalars = true;
    visitor.begin = [](const PlySourceGeometry &g) {
        return g.vertexCount == 4 && g.colors && !g.gaussian && !g.hasSplatFields && !g.hasOtherData;
    };
    visitor.vertex = [&](qint64 i, const PlySourceVertex &v) {
        if (i != rows.size() || !v.sourceScalars) return false;
        QJsonArray row;
        for (double value : *v.sourceScalars) row.append(value);
        rows.append(row);
        return true;
    };
    QString error;
    if (!PlyPointCloudLoader::visitSourceGeometry(o.destinationPath, visitor, error)
        || rows.size() != 4 || readFile(source) != bytes || readFile(side) != projection) return 11;
    const auto data = QJsonDocument(rows).toJson(QJsonDocument::Compact);
    return std::fwrite(data.constData(), 1, size_t(data.size()), stdout) == size_t(data.size()) ? 0 : 12;
}
