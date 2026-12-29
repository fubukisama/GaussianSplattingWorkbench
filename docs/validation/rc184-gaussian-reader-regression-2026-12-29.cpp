// Only the RC184 driver supplies small synthetic files and a fresh output directory.
#include "ModelExport.h"
#include "PlyPointCloudLoader.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <cstdio>
#include <stdexcept>

using namespace gsw;
namespace {
void require(bool condition, const QString &why) {
    if (!condition) throw std::runtime_error(why.toStdString());
}

QJsonArray visit(const QString &path, int dims, QString &error, bool complete) {
    QJsonArray rows;
    PlyGaussianVisitor v;
    v.beginWithDimensions = [&](qint64 n, int degree, bool, int axes) {
        return n == 4 && axes == dims && degree == 4;
    };
    v.gaussian = [&](qint64 index, const std::array<double,86> &values) {
        if (index != rows.size()) return false;
        QJsonArray row;
        for (int i = 0; i < 86; ++i)
            if (dims != 2 || i != 9) row.append(values[i]);
        rows.append(row);
        return true;
    };
    const bool ok = PlyPointCloudLoader::visitSourceGaussians(path, v, error);
    require(ok == complete && ok == error.isEmpty() && rows.size() == (ok ? 4 : 2),
            "unexpected visitor result " + error);
    return rows;
}

QJsonObject run(const QStringList &args) {
    const int dims = args[1].toInt();
    const QDir d(args[3]);
    require((dims == 2 || dims == 3) && d.exists() && d.isEmpty(), "fresh sandbox only");
    ModelExportOptions o;
    o.sourcePath = args[2];
    const auto cloud = PlyPointCloudLoader::load(o.sourcePath);
    require(cloud.isValid() && cloud.hasGaussianAttributes && cloud.hasSurfelAttributes == (dims == 2)
            && cloud.coordinates.unitDeclared && cloud.coordinates.unit == SceneLengthUnit::Centimetres,
            "invalid source " + cloud.error);
    o.coordinates = cloud.coordinates;
    o.sceneUnit = o.coordinates.unit;
    o.sceneUnitDeclared = true;
    o.pivot = o.coordinates.globalFromLocal(cloud.center());
    o.recordedRepresentation = "gaussian";
    o.transform = {QVector3D(.75f,-5.25f,3.5f), QQuaternion(1,2,2,0).normalized(), QVector3D(1.75f,1.75f,1.75f)};
    QString error;
    QJsonObject result{{"source",visit(o.sourcePath, dims, error, true)},
                       {"pivot",QJsonArray{o.pivot.x,o.pivot.y,o.pivot.z}}};
    o.destinationPath = d.filePath("original.ply");
    const auto raw = exportModelFile(o);
    require(raw.success && !raw.cancelled, raw.error);
    o.applyTransform = true;
    o.destinationPath = d.filePath("placed.ply");
    if (args.size() == 5) {
        const auto guard = d.filePath("existing.ply");
        require(QFile::copy(o.sourcePath,guard), "create synthetic prior target");
        const auto check = [&](ModelExportOptions variant) {
            const auto first = exportModelFile(variant);
            require(!first.success && !first.cancelled && !first.error.isEmpty()
                    && !QFileInfo::exists(variant.destinationPath), "expected refusal");
            variant.destinationPath = guard;
            const auto second = exportModelFile(variant);
            QFile prior(guard), source(o.sourcePath);
            require(!second.success && !second.cancelled && second.error == first.error &&
                    prior.open(QIODevice::ReadOnly) && source.open(QIODevice::ReadOnly)
                    && prior.readAll() == source.readAll(), "prior target changed or different refusal");
            return first.error;
        };
        auto broken = o;
        broken.sourcePath = args[4];
        result["prefix"] = visit(broken.sourcePath, dims, error, false);
        result["visitorError"] = error;
        result["bakeError"] = check(broken);
        auto stretch = o;
        stretch.transform.scale = QVector3D(1.5f,.75f,2.25f);
        result["stretchError"] = check(stretch);
    }
    const auto out = exportModelFile(o);
    require(out.success && !out.cancelled, "bake " + out.error);
    error.clear();
    result["placed"] = visit(o.destinationPath, dims, error, true);
    return result;
}
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc != 4 && argc != 5) return 4;
    try {
        std::puts(QJsonDocument(run(app.arguments())).toJson(QJsonDocument::Compact).constData());
    } catch (const std::exception &e) {
        std::fprintf(stderr, "%s\n",e.what());
        return 1;
    }
}
