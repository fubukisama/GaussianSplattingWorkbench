// Use the paired synthetic runner only. No window, GL setup or production data.
#include "ModelExport.h"
#include "PlyPointCloudLoader.h"
#include "ScenePointEdits.h"
#include "WorkspaceDocument.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <cstdio>
#include <stdexcept>

using namespace gsw;
namespace {
void require(bool ok, const QString &reason) {
    if (!ok) throw std::runtime_error(reason.toStdString());
}

QByteArray digest(const QString &path) {
    QFile file(path);
    require(file.open(QIODevice::ReadOnly), "read synthetic artifact");
    return QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex();
}

PointCloudData loadCloud(const QString &path, int axes, int degree, int count) {
    auto data = PlyPointCloudLoader::load(path);
    require(data.isValid(), data.error);
    require(data.hasGaussianAttributes && data.hasSurfelAttributes == (axes == 2) &&
            data.sourceVertexCount == count && data.vertices.size() == count &&
            data.sphericalHarmonics.degree == degree, "native Gaussian schema");
    require(data.coordinates.unitDeclared && data.coordinates.unit == SceneLengthUnit::Centimetres,
            "explicit centimetres");
    return data;
}

QJsonArray readBack(const QString &path, int axes, int degree, int count) {
    const auto data = loadCloud(path, axes, degree, count);
    const auto &sh = data.sphericalHarmonics;
    const int rest = (degree+1)*(degree+1)-1;
    require(sh.sourceIndices.size() == count && sh.coefficients.size() == count*(rest+1)*3,
            "native SH buffer size");
    QJsonArray rows;
    PlyGaussianVisitor visitor;
    visitor.beginWithDimensions = [&](qint64 n, int band, bool, int dims) {
        return n == count && band == degree && dims == axes;
    };
    visitor.gaussian = [&](qint64 index, const std::array<double,86> &v) {
        if (index != rows.size() || sh.sourceIndices.at(index) != index) return false;
        // Native source visitor is channel-major. CPU preview storage interleaves RGB.
        for (int c = 0; c < 3; ++c) for (int k = 0; k <= rest; ++k) {
            const float expected = float(k == 0 ? v[3+c] : v[14+c*rest+k-1]);
            if (sh.coefficients.at((index*(rest+1)+k)*3+c) != expected) return false;
        }
        QJsonArray row;
        for (int j = 0; j < 14 + 3*rest; ++j) {
            if (axes == 2 && j == 9) continue; // unused slot in the generic visitor
            row.append(v[j]);
        }
        rows.append(row);
        return true;
    };
    QString error;
    require(PlyPointCloudLoader::visitSourceGaussians(path, visitor, error) && rows.size() == count,
            "source visitor / CPU buffer: " + error);
    return rows;
}

ModelExportOptions options(const WorkspaceDocument &doc, int axes, int degree) {
    const auto layers = doc.sceneObjects();
    require(layers.size()==1 && doc.activeSceneId()==layers[0].id, "active layer");
    const auto &o = layers[0];
    const auto data = loadCloud(o.path,axes,degree,4);
    ModelExportOptions opt;
    opt.sourcePath = o.path;
    opt.coordinates = data.coordinates;
    opt.pivot = opt.coordinates.globalFromLocal(data.center());
    opt.transform = {o.translation,o.rotation,o.scale};
    opt.sceneUnitScale = 1.;
    opt.sceneUnit = opt.coordinates.unit;
    opt.sceneUnitDeclared = opt.coordinates.unitDeclared;
    opt.recordedRepresentation = "gaussian";
    opt.deletedVertices = o.savedDeletion;
    opt.applyTransform = true;
    return opt;
}

void writeNew(ModelExportOptions o, const QString &path) {
    require(!QFileInfo::exists(path), "fresh output");
    o.destinationPath = path;
    const auto w = exportModelFile(o);
    require(w.success && !w.cancelled && QFileInfo(path).isFile(), "write: " + w.error);
}

void expectRefusal(ModelExportOptions o, const QString &path, const QString &reason) {
    const bool existing = QFileInfo::exists(path);
    const auto before = existing ? digest(path) : QByteArray();
    o.destinationPath = path;
    const auto w = exportModelFile(o);
    require(!w.success && !w.cancelled && w.error.contains(reason) &&
            (existing ? digest(path) == before : !QFileInfo::exists(path)),
            "expected refusal: " + reason + " / " + w.error);
}

QJsonObject exercise(const QDir &d, int axes, const QString &mode) {
    const bool masked = mode == "masked";
    const int degree = mode == "stretch" ? 0 : 4;
    const auto source = d.filePath("input.ply");
    const auto sourceHash = digest(source);
    const auto guard = d.filePath("existing.ply");
    const auto saved = d.filePath("scene.gsw");
    const auto placed = d.filePath("placed.ply");
    require(d.mkdir("work") && d.mkdir("moved") && QFile::copy(source,guard), "new scratch only");
    WorkspaceDocument doc;
    QString error;
    require(doc.createUntitled(d.filePath("work"),"Test",&error),error);
    require(doc.addScenePath(source,&error),error);
    const auto id = doc.activeSceneId();
    const QVector3D translation{.75f,-5.25f,3.5f};
    const QQuaternion orientation(1,2,2,0);
    const auto scale = mode == "similarity" ? QVector3D{1.75f,1.75f,1.75f} :
                       mode == "mirror" ? QVector3D{-1.75f,1.75f,1.75f} : QVector3D{1.5f,.75f,2.25f};
    require(doc.setSceneTransform(translation,orientation,scale,&error),error);
    auto before = options(doc,axes,degree);
    require(before.deletedVertices.isEmpty() && before.transform.scale == scale, "initial layer state");
    const auto initial = readBack(source,axes,degree,4);
    auto raw = before;
    raw.applyTransform = false;
    writeNew(raw,d.filePath("original.ply"));
    expectRefusal(before,source,"cannot overwrite its source");
    if (axes == 3) {
        auto spz = before;
        spz.format = ModelExportFormat::Spz;
        expectRefusal(spz,d.filePath("placed.spz"),"requires original coordinates");
    }
    QList<ScenePointEditSnapshot> edits;
    if (masked) {
        expectRefusal(before,guard,"non-zero directional SH");
        expectRefusal(before,placed,"non-zero directional SH");
        QBitArray mask(4,false);
        mask.setBit(2); // only this original row has nonzero degree-four coefficients
        const QFileInfo f(source);
        edits.append(ScenePointEditSnapshot{id,source,mask,f.size(),f.lastModified().toMSecsSinceEpoch()});
        before.deletedVertices = mask;
    }
    const auto direct = d.filePath("direct.ply");
    writeNew(before,direct);
    require(doc.saveWithScenePointEdits(edits,[&]{return doc.save(saved,&error);},&error),error);
    const auto originalPackage = digest(saved);
    const auto moved = d.filePath("moved/移動 テスト.gsw");
    require(QFile::copy(saved,moved), "copy package");
    WorkspaceDocument reopened;
    require(reopened.load(moved,&error),error);
    const auto after = options(reopened,axes,degree);
    const auto &pivot = after.pivot;
    const auto &q = after.transform.rotation;
    require(id == reopened.activeSceneId() && after.sourcePath != source &&
            QFileInfo(after.sourcePath).canonicalFilePath().startsWith(QDir(reopened.rootPath()).canonicalPath()+"/") &&
            digest(after.sourcePath) == sourceHash && after.deletedVertices == before.deletedVertices &&
            after.transform.scale == scale && after.transform.translation == translation &&
            q == before.transform.rotation && pivot.x == before.pivot.x &&
            pivot.y == before.pivot.y && pivot.z == before.pivot.z, "saved state or pivot");
    if (masked) {
        const auto o = reopened.sceneObjects().first();
        require(pointEdits::boundSourceSha256(reopened.rootPath(),o.pointEditKey,4).toLatin1() == sourceHash,
                "saved mask binding");
    }
    auto cancel = after;
    cancel.destinationPath = guard;
    int last = -1;
    cancel.progress = [&](int p) { last = p; return p == 99; };
    const auto stopped = exportModelFile(cancel);
    require(!stopped.success && stopped.cancelled && last == 99 && digest(guard)==sourceHash, "late cancel");
    writeNew(after,placed);
    require(digest(placed)==digest(direct), "direct vs reopened output");
    const auto out = readBack(placed,axes,degree,masked ? 3 : 4);
    require(digest(guard)==sourceHash && digest(source)==sourceHash && digest(after.sourcePath)==sourceHash &&
            digest(saved)==originalPackage && digest(moved)==originalPackage &&
            !reopened.isModified(), "source, project or prior destination changed");
    return {{"pivot",QJsonArray{pivot.x,pivot.y,pivot.z}},
            {"rotation",QJsonArray{q.scalar(),q.x(),q.y(),q.z()}},
            {"original",initial},{"output",out}};
}
} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc,argv);
    const auto a = app.arguments();
    if (argc!=4 || (a[2]!="2" && a[2]!="3") ||
        !QStringList{"similarity","mirror","stretch","masked"}.contains(a[3])) return 1;
    try {
        const auto values = exercise(QDir(a[1]),a[2].toInt(),a[3]);
        puts(QJsonDocument(values).toJson(QJsonDocument::Compact).constData());
        return 0;
    } catch (const std::exception &e) {
        fprintf(stderr,"%s\n",e.what());
        return 2;
    }
}
