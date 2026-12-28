// RC101. Only run on the private fixtures made by the companion Python driver.
#include "LasPointProcess.h"
#include "ModelExport.h"
#include "PlyPointCloudLoader.h"
#include "WorkspaceDocument.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <cstdio>
using namespace gsw;

static QByteArray bytes(const QString &p) {
    QFile f(p);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static QString sha(const QString &p) {
    return QString::fromLatin1(QCryptographicHash::hash(bytes(p), QCryptographicHash::Sha256).toHex());
}
static bool marker(const QString &p) {
    QFile f(p);
    return f.open(QIODevice::WriteOnly | QIODevice::NewOnly) && f.write("KEEP") == 4;
}
static QStringList stages(const QDir &d) {
    return d.entryList({"las-points-*", ".gsw-las-*"}, QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot);
}
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "check %d: %s %s\n", __LINE__, #x, qPrintable(error)); return 3; } } while (false)

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (argc == 3 && args[1] == "--internal-las-transaction") return lidar::workerMain(args[2]);
    if (argc != 3) return 2;
    const QDir d(args[2]);
    QString error;
    CHECK(d.isAbsolute() && d.exists() && QFileInfo(d.filePath("rc101.synthetic")).isFile());
    const auto p = [&](const QString &name) { return d.filePath(name); };
    const QStringList names{"zero.las", "legacy.laz", "測量 属性.laz"};
    WorkspaceDocument doc;
    QJsonArray details;
    if (args[1] == "create") {
        const auto root = p("project");
        CHECK(d.mkdir("project") && doc.create(root, &error));
        const QDir src(p("external"));
        for (int i = 0; i < names.size(); ++i) {
            const auto file = src.filePath(names[i]);
            if (i == 2) {
                const auto before = stages(QDir(root));
                const auto active = doc.activeSceneId();
                auto bad = lidar::importIsolated(src.filePath("short.las"), root, "en_US", {});
                CHECK(!bad.ok && !bad.cancelled && !bad.stage && !bad.error.isEmpty());
                int last = -1;
                auto stop = lidar::importIsolated(file, root, "en_US", [&](int n) {
                    last = n; return n == 100;
                });
                CHECK(!stop.ok && stop.cancelled && !stop.stage && last == 100);
                CHECK(doc.sceneObjects().size() == i && doc.activeSceneId() == active && before == stages(QDir(root)));
            }
            auto a = lidar::importIsolated(file, root, "en_US", {});
            error = a.error;
            CHECK(a.ok && a.stage && a.metadata["pointCount"].toInteger() == 5);
            CHECK(sha(file) == a.metadata["sourceSha256"] && sha(a.path) == a.metadata["workingSha256"]);
            CHECK(bytes(lidar::companion(a.path)) == bytes(file));
            CHECK(doc.adoptLasPointCloud(a.path, a.metadata, true, true, &error));
            a.stage->setAutoRemove(false);
            const auto layer = doc.sceneObjects().last();
            CHECK(layer.id == doc.activeSceneId() && layer.hasPointIntensity() && layer.intensityView == (i == 0));
            if (i == 2) CHECK(doc.setPointIntensityView(layer.id, true));
        }
        CHECK(!QFileInfo::exists(p("full.gsw")) && doc.save(p("full.gsw"), &error));
    } else if (args[1] == "reopen" || args[1] == "masked") {
        const bool masked = args[1] == "masked";
        CHECK(!d.exists("external") && !d.exists("project"));
        CHECK(doc.load(p(masked ? "travel/cut.gsw" : "travel/full.gsw"), &error));
        CHECK(!doc.isModified() && !doc.keepsLegacyGswOnSave());
        const auto layers = doc.sceneObjects();
        CHECK(layers.size() == 3 && doc.activeSceneId() == layers.last().id);
        QBitArray mask(5);
        mask.setBit(1); mask.setBit(3);
        for (int i = 0; i < names.size(); ++i) {
            const auto &a = layers[i];
            CHECK(a.lasCloud["name"] == names[i] && a.vertexCount == 5 && a.hasPointIntensity());
            CHECK(a.intensityView == (i != 1) && (masked && i == 2 ? a.savedDeletion == mask : !a.savedDeletion.count(true)));
            const auto raw = lidar::companion(a.path);
            CHECK(sha(raw) == a.lasCloud["sourceSha256"] && sha(a.path) == a.lasCloud["workingSha256"]);
            const auto cloud = PlyPointCloudLoader::load(a.path);
            CHECK(cloud.isValid() && cloud.sourceVertexCount == 5);
            if (i == 0) CHECK(!cloud.coordinates.unitDeclared && cloud.coordinates.unit == SceneLengthUnit::Unknown);
            const auto stem = args[1] + QString::number(i);
            CHECK(QFile::copy(a.path, p(stem + ".ply")));
            details.append(QJsonObject{{"id", a.id}, {"metadata", a.lasCloud},
                {"declared", cloud.coordinates.unitDeclared}, {"unit", int(cloud.coordinates.unit)}});
            ModelExportOptions opt;
            opt.sourcePath = a.path; opt.coordinates = cloud.coordinates;
            opt.surveySource = a.lasCloud; opt.surveyWorkerLanguage = "en_US";
            opt.deletedVertices = a.savedDeletion;
            opt.format = i == 1 ? ModelExportFormat::Las : ModelExportFormat::Laz;
            opt.destinationPath = p(stem + (i == 1 ? ".las" : ".laz"));
            CHECK(!QFileInfo::exists(opt.destinationPath));
            if (i == 2) {
                const auto dest = opt.destinationPath;
                const auto before = stages(d);
                CHECK(marker(dest));
                int last = -1;
                opt.progress = [&](int n) { last = n; return n == 100; };
                auto stopped = exportModelFile(opt);
                CHECK(!stopped.success && stopped.cancelled && last == 100 && bytes(dest) == "KEEP");
                opt.progress = {};
                opt.applyTransform = true;
                auto transform = exportModelFile(opt);
                CHECK(!transform.success && !transform.cancelled && bytes(dest) == "KEEP");
                opt.applyTransform = false;
                opt.surveySource = layers[1].lasCloud;
                auto wrong = exportModelFile(opt);
                CHECK(!wrong.success && !wrong.cancelled && !wrong.error.isEmpty() && bytes(dest) == "KEEP");
                opt.surveySource = a.lasCloud;
                CHECK(stages(d) == before);
            }
            const auto result = exportModelFile(opt);
            error = result.error;
            CHECK(result.success && !result.cancelled && QFileInfo(opt.destinationPath).size() > 227);
            CHECK(sha(raw) == a.lasCloud["sourceSha256"] && sha(a.path) == a.lasCloud["workingSha256"]);
        }
        if (!masked) {
            const auto &a = layers.last();
            const QFileInfo info(a.path);
            const ScenePointEditSnapshot edit{a.id, a.path, mask, info.size(), info.lastModified().toMSecsSinceEpoch()};
            CHECK(!d.exists("travel/cut.gsw"));
            CHECK(doc.saveWithScenePointEdits({edit}, [&]{return doc.save(p("travel/cut.gsw"), &error);}, &error));
        }
    } else if (args[1] == "scalar") {
        for (const QString &name : QStringList{"byte", "word", "plain", "missing", "extra"}) {
            ModelExportOptions opt;
            opt.sourcePath = p(name + ".ply");
            opt.destinationPath = p(name + ".laz");
            opt.format = ModelExportFormat::Laz;
            const bool reject = name == "missing" || name == "extra";
            CHECK(marker(opt.destinationPath));
            auto r = exportModelFile(opt);
            error = r.error;
            if (reject) CHECK(!r.success && !r.cancelled && !r.error.isEmpty() && bytes(opt.destinationPath) == "KEEP");
            else CHECK(r.success && !r.cancelled && QFileInfo(opt.destinationPath).size() > 227);
        }
    } else return 2;
    std::puts(QJsonDocument(details).toJson(QJsonDocument::Compact).constData());
}
