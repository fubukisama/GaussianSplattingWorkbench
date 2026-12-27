// Standalone CPU probe. Use filenames from the adjacent synthetic fixture script.
#include "PlyPointCloudLoader.h"
#include "PlyPayload.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <cstdio>
using namespace gsw;

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc != 2) return 2;
    const auto path = app.arguments().at(1);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return 2;
    QCryptographicHash sha(QCryptographicHash::Sha256);
    if (!sha.addData(&f) || !f.seek(0)) return 2;
    ply::Payload payload;
    while (!f.atEnd()) {
        const auto line = QString::fromLatin1(f.readLine()).trimmed();
        if (line == "end_header") break;
        payload.observe(line);
    }
    const bool complete = payload.complete(f);
    f.close();
    const auto cloud = PlyPointCloudLoader::load(path);
    const auto &coord = cloud.coordinates;
    QJsonArray display, source;
    for (const auto &v : cloud.vertices) {
        const auto p = coord.globalFromLocal({v.x, v.y, v.z});
        display.append(QJsonArray{qint64(v.sourceIndex), p.x,p.y,p.z, v.red,v.green,v.blue});
    }
    PlyGeometryVisitor visitor;
    visitor.includeSourceScalars = true;
    QString error;
    QJsonArray names;
    visitor.begin = [&](const PlySourceGeometry &g) {
        names = QJsonArray::fromStringList(g.scalarNames);
        return true;
    };
    visitor.vertex = [&](qint64 i, const PlySourceVertex &v) {
        if (!v.sourceScalars) return false;
        QJsonArray raw;
        for (double d : *v.sourceScalars) raw.append(d);
        source.append(QJsonArray{i,v.position.x,v.position.y,v.position.z,
                                 v.color.x(),v.color.y(),v.color.z(),raw});
        return true;
    };
    const bool read = PlyPointCloudLoader::visitSourceGeometry(path, visitor, error);
    QJsonObject result{{"sha256",QString::fromLatin1(sha.result().toHex())},{"extent",complete},
        {"load",cloud.isValid()},{"error",cloud.error},{"sourceCount",cloud.sourceVertexCount},
        {"splat",cloud.hasGaussianAttributes || cloud.hasSurfelAttributes},{"previewOnly",cloud.previewOnly},
        {"double",coord.sourceUsesFloat64},{"declared",coord.unitDeclared},
        {"unit",coord.unitDeclared ? sceneLengthUnitSymbol(coord.unit) : QString()},
        {"shift",coord.automaticDisplayShift},{"display",display},
        {"visit",read},{"visitError",error},{"fields",names},{"rows",source},{"qt",qVersion()}};
    std::puts(QJsonDocument(result).toJson(QJsonDocument::Compact).constData());
}
