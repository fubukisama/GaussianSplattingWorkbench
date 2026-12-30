// Synthetic QA driver only. Every write uses a fresh test directory or file name.
#include "ModelExport.h"
#include "SourceCropPartition.h"
#include "TextPointImport.h"
#include "WorkspaceDocument.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QJsonDocument>
#include <cstdio>

using namespace gsw;

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc != 5) return 2;
    const auto args = app.arguments();
    const QDir dir(args[1]);
    const auto package = dir.filePath("points.gsw");
    QString error;
    auto fail = [&](int line) {
        std::fprintf(stderr, "probe %d %s\n", line, qPrintable(error));
        return 3;
    };
#define CHECK(expr) do { if (!(expr)) return fail(__LINE__); } while (false)
    WorkspaceDocument doc;
    if (args[2] == "read") {
        CHECK(doc.load(package, &error));
        const auto layer = doc.sceneObjects().back();
        for (auto format : {ModelExportFormat::Csv, ModelExportFormat::Xyz}) {
            ModelExportOptions opt;
            opt.sourcePath = layer.path;
            opt.deletedVertices = layer.savedDeletion;
            opt.format = format;
            opt.destinationPath = dir.filePath(args[3] + (format == ModelExportFormat::Csv ? ".csv" : ".xyz"));
            CHECK(!QFileInfo::exists(opt.destinationPath));
            const auto result = exportModelFile(opt);
            error = result.error;
            CHECK(result.success);
        }
    } else {
        CHECK(!QFileInfo::exists(package) && dir.mkdir("work") && doc.create(dir.filePath("work"), &error));
        const auto p = textpoints::inspect(dir.filePath("source.csv"));
        CHECK(p.error.isEmpty() && !p.standard && p.headerLine == 1);
        auto map = p.suggested;
        // The same explicit selections as Import Text Point Cloud (Map Columns).
        if (p.names.contains("text_color_valid")) {
            CHECK(map.colorValidityColumn < 0);
            for (int i = 0; i < 3; ++i) map.col[i+3] = i+3;
            map.colorValidityColumn = p.names.indexOf("text_color_valid");
            map.color = args[3] == "65535" ? textpoints::ColorScale::Word :
                        args[3] == "1" ? textpoints::ColorScale::Unit : textpoints::ColorScale::Byte;
        }
        if (p.names.contains("intensity_valid")) {
            CHECK(map.intensityValidityColumn < 0 && map.col[6] < 0);
            map.col[6] = p.names.indexOf("intensity");
            map.intensityValidityColumn = p.names.indexOf("intensity_valid");
        }
        auto converted = textpoints::convert(p, map, doc.rootPath());
        error = converted.error;
        CHECK(converted.stage && doc.adoptTextPointCloud(converted.path, converted.metadata, false, true, &error));
        converted.stage->setAutoRemove(false);
        const auto layer = doc.sceneObjects().front();
        if (args[4] == "crop") {
            CHECK(QDir(doc.rootPath()).mkdir("tiles"));
            QTemporaryDir spool(dir.filePath("spool-XXXXXX"));
            CHECK(spool.isValid());
            crop::Request req;
            req.source = layer.path;
            req.region.low = {0, 0, 0};
            req.region.high = {5, 3, 3};
            const QDir out(QDir(doc.rootPath()).filePath("tiles"));
            crop::Partition part(req, QDir(spool.path()), {});
            crop::cropPly(req, out, part, {});
            CHECK(part.buckets().size() == 1);
            const auto &bucket = part.buckets().cbegin().value();
            SceneObject tile;
            tile.path = out.filePath("crop.ply");
            tile.vertexCount = bucket.count;
            tile.textCloud = layer.textCloud;
            tile.textCloud["name"] = "crop.ply";
            tile.textCloud["pointCount"] = bucket.count;
            tile.textCloud["validColorCount"] = bucket.validColor;
            tile.textCloud["validIntensityCount"] = bucket.validIntensity;
            tile.textCloud.remove("intensityRange");
            if (bucket.validIntensity)
                tile.textCloud["intensityRange"] = QJsonArray{bucket.minIntensity, bucket.maxIntensity};
            CHECK(doc.appendSourceCrop(layer.id, {tile}, true, &error));
        }
        QList<ScenePointEditSnapshot> edits;
        if (args[4] == "edit" || args[4] == "all") {
            const QFileInfo info(layer.path);
            QBitArray deleted(layer.vertexCount, args[4] == "all");
            CHECK(deleted.size() >= 10);
            deleted.setBit(1);
            deleted.setBit(8);
            edits.append({layer.id, layer.path, deleted, info.size(), info.lastModified().toMSecsSinceEpoch()});
        }
        CHECK(doc.saveWithScenePointEdits(edits, [&]{ return doc.save(package, &error); }, &error));
    }
    QJsonArray list;
    for (const auto &layer : doc.sceneObjects())
        list.append(QJsonObject{{"id", layer.id}, {"meta", layer.textCloud},
                                {"removed", layer.savedDeletion.count(true)}});
    std::puts(QJsonDocument(list).toJson(QJsonDocument::Compact).constData());
}
