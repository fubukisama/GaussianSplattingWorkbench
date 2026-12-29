// Headless synthetic regression. Only invoke via the matching RC152 runner.
#include "WorkspaceDocument.h"
#include "PlyPointCloudLoader.h"
#include "SourceCloudCrop.h"
#include "SourceCropPlacement.h"
#include "ScenePointEdits.h"
#include "E57Import.h"
#include "PtxImport.h"
#include "LasPointProcess.h"
#include "ModelExport.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <cstdio>
#include <stdexcept>

using namespace gsw;
namespace {
void check(bool ok, const QString &what) {
    if (!ok) throw std::runtime_error(what.toStdString());
}
QString sha(const QString &path) {
    QFile f(path);
    check(f.open(QIODevice::ReadOnly), "read synthetic artifact");
    return QString::fromLatin1(QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex());
}
SceneObject find(const WorkspaceDocument &doc, const QString &id) {
    for (const auto &o : doc.sceneObjects()) if (o.id == id) return o;
    throw std::runtime_error("lost layer");
}
QJsonArray xyz(const SceneCoordinate3D &p) { return {p.x,p.y,p.z}; }

ModelExportOptions options(const SceneObject &o, const PointCloudData &data) {
    check(data.isValid() && data.sourcePositions.size() == o.vertexCount, "full small cloud");
    const auto &c = data.coordinates;
    if (!o.lasCloud.isEmpty()) check(!c.unitDeclared, "LAS working unit");
    else check(c.unitDeclared && c.unit == SceneLengthUnit::Metres, "declared PLY station unit");
    ModelExportOptions opt;
    opt.sourcePath = o.path;
    opt.coordinates = c;
    opt.sceneUnit = c.unit;
    opt.sceneUnitDeclared = c.unitDeclared;
    opt.sceneUnitScale = 1.;
    opt.pivot = c.globalFromLocal(data.center());
    opt.applyTransform = true;
    opt.transform = {o.translation, o.rotation, o.scale};
    opt.deletedVertices = o.savedDeletion;
    opt.surveySource = o.lasCloud;
    opt.surveyWorkerLanguage = "en_US";
    return opt;
}

void adopt(WorkspaceDocument &doc, const QString &fmt, const QString &src) {
    QString err;
    if (fmt == "e57") {
        auto s = readE57Stations(src, doc.rootPath());
        check(s.stage && s.layers.size() == 4, "E57: " + s.error);
        check(doc.adoptE57Stations(s.layers, true, true, &err), err);
        s.stage->setAutoRemove(false);
        check(doc.activateSceneObject(doc.sceneObjects().last().id), "station four");
    } else if (fmt == "ptx") {
        auto s = ptx::readCyclone(src, doc.rootPath());
        check(s.stage && s.layers.size() == 1, "PTX: " + s.error);
        check(doc.adoptPtxStations(s.layers, true, true, &err), err);
        s.stage->setAutoRemove(false);
    } else {
        auto s = lidar::importIsolated(src, doc.rootPath(), "en_US", {});
        check(s.ok && s.stage, "LAS import: " + s.error);
        check(doc.adoptLasPointCloud(s.path, s.metadata, true, true, &err), err);
        s.stage->setAutoRemove(false);
    }
}

void verifyOrigin(const SceneObject &o, const QString &fmt, const QString &digest, bool parent) {
    if (fmt == "e57") {
        const auto m = o.e57Station;
        check(m["index"] == 4 && m["guid"] == "{AAD17DD1-281A-437A-86C4-1240E2EE6273}" &&
              m["pointCount"].toInteger() == o.vertexCount && m.contains("cropTile") != parent, "E57 station");
    } else if (fmt == "ptx") {
        const auto m = o.textCloud["ptxSource"].toObject();
        check(m["index"] == 1 && m["sourceSha256"] == digest && m["sourceCellCount"] == 8 &&
              m["missingCells"] == 2 && o.textCloud["pointCount"].toInteger() == o.vertexCount, "PTX station");
    } else {
        const auto m = o.lasCloud;
        check(m["workingSha256"] == sha(o.path) && m["sourceSha256"] == sha(lidar::companion(o.path)) &&
              (!parent || m["sourceSha256"] == digest) && m["pointCount"].toInteger() == o.vertexCount, "LAS pair");
    }
}

crop::Request requestFor(const WorkspaceDocument &doc, const SceneObject &parent) {
    crop::Request r;
    QFileInfo fi(parent.path);
    r.source = fi.absoluteFilePath();
    r.survey = parent.lasCloud;
    r.loadedBytes = fi.size();
    r.loadedModifiedMs = fi.lastModified().toMSecsSinceEpoch();
    if (!parent.pointEditKey.isEmpty()) {
        r.editSourceSha256 = pointEdits::boundSourceSha256(doc.rootPath(), parent.pointEditKey, parent.vertexCount);
        check(r.editSourceSha256 == sha(parent.path), "deletion binding");
    }
    r.prepareLayers = true;
    const double x = r.survey.isEmpty() ? 0. : 127000.;
    const double y = r.survey.isEmpty() ? 0. : -41000.;
    const double z = r.survey.isEmpty() ? 0. : 22.;
    r.region.low = {x+2, y-1, z-1};
    r.region.high = {x+5, y+10, z+10};
    r.region.grid = {2,1,1};
    return r;
}

// Match the metadata handoff in SourceCropWindow.cpp. All crop, pivot and
// document operations below are production functions, with no widget/GL.
SceneObject addition(const SceneObject &parent, const QDir &dir, const QJsonObject &t) {
    SceneObject o;
    const auto name = t["file"].toString();
    o.vertexCount = t["count"].toInteger();
    o.intensityView = parent.intensityView;
    if (t.contains("working")) {
        o.path = dir.filePath(t["working"].toString());
        o.lasCloud = t["lasCloud"].toObject();
    } else {
        o.path = dir.filePath("tiles/" + name);
        o.e57Station = parent.e57Station;
        o.textCloud = parent.textCloud;
        for (auto *m : {&o.e57Station, &o.textCloud}) {
            if (m->isEmpty()) continue;
            (*m)["pointCount"] = o.vertexCount;
            (*m)["validIntensityCount"] = t["validIntensityCount"];
            if (m == &o.e57Station) (*m)["cropTile"] = name;
            else {
                (*m)["name"] = name;
                (*m)["validColorCount"] = t["validColorCount"];
                m->remove("intensityRange");
                if (t.contains("intensityRange")) (*m)["intensityRange"] = t["intensityRange"];
            }
        }
    }
    return o;
}

QStringList cropLayers(WorkspaceDocument &doc, const QString &id) {
    const auto parent = find(doc, id);
    const auto opt = options(parent, PlyPointCloudLoader::load(parent.path));
    const auto before = doc.sceneCollectionJson();
    QTemporaryDir stage(QDir(doc.rootPath()).filePath("cloud-crop-XXXXXX"));
    check(stage.isValid(), "stage");
    QDir dir(stage.path());
    auto result = crop::runIsolated(requestFor(doc,parent), parent.savedDeletion, dir, "en_US", {});
    check(result.ok, "worker: " + result.error);
    const auto rows = result.manifest["tiles"].toArray();
    const auto translations = crop::tileTranslations(parent, opt.pivot, rows);
    check(rows.size() == 2 && translations.has_value(), "two tile pivots");
    QList<SceneObject> additions;
    for (const auto &v : rows) additions.append(addition(parent, dir, v.toObject()));
    QString err;
    auto bad = additions;
    ++bad.last().vertexCount;
    check(!doc.appendSourceCrop(id,bad,true,&err,*translations) && doc.sceneCollectionJson() == before,
          "late mismatch must not append an earlier tile");
    err.clear();
    check(doc.appendSourceCrop(id,additions,true,&err,*translations), "append: " + err);
    stage.setAutoRemove(false);
    const auto list = doc.sceneObjects();
    const auto &first = list.at(list.size()-2);
    check(doc.activeSceneId() == first.id && first.visible && !list.last().visible, "new layer selection");
    return {id,first.id,list.last().id};
}

QJsonObject observe(const WorkspaceDocument &doc, const QStringList &ids,
                    const QString &fmt, const QString &digest, const QDir *out = nullptr) {
    const auto parent = find(doc, ids.first());
    QJsonObject result;
    for (int i = 0; i < ids.size(); ++i) {
        const auto o = find(doc, ids[i]);
        verifyOrigin(o, fmt, digest, i == 0);
        check(o.rotation == parent.rotation && o.scale == parent.scale &&
              (!i || (o.savedDeletion.isEmpty() && o.pointEditKey.isEmpty())), "tile TRS/edit state");
        const auto data = PlyPointCloudLoader::load(o.path);
        auto opt = options(o, data);
        const auto &c = data.coordinates;
        const auto mat = opt.transform.matrix(c.localFromGlobal(opt.pivot));
        QJsonArray placed;
        for (auto p : data.sourcePositions) placed.append(xyz(c.globalFromLocal(mat.map(p.toVector3D()))));
        const QString name = QString::number(i);
        const auto work = sha(o.path);
        result[name] = QJsonObject{{"pivot",xyz(opt.pivot)},{"cpu",placed},{"work",work},
                                   {"edit",o.pointEditKey},{"raw",o.lasCloud["sourceSha256"].toString()}};
        if (!out) continue;
        check(QFile::copy(o.path, out->filePath(name+".ply")), "copy work");
        opt.destinationPath = o.path;
        check(!exportModelFile(opt).success && sha(o.path) == work, "do not overwrite work file");
        opt.destinationPath = out->filePath(name+"-placed.ply");
        auto exported = exportModelFile(opt);
        check(exported.success, "placed PLY: " + exported.error);
        if (!o.lasCloud.isEmpty()) {
            opt.format = ModelExportFormat::Las;
            opt.destinationPath = out->filePath(name+".las");
            check(!exportModelFile(opt).success && !QFileInfo::exists(opt.destinationPath), "no transformed LAS");
            opt.applyTransform = false;
            const auto raw = exportModelFile(opt);
            check(raw.success, "source LAS: " + raw.error);
        }
        check(sha(o.path) == work, "export source bytes");
        verifyOrigin(o,fmt,digest,i == 0);
    }
    return result;
}

QJsonObject run(const QString &fmt, const QString &src, const QDir &d, const QString &mode) {
    check(QDir().mkdir(d.absolutePath()) && d.mkdir("work") && d.mkdir("moved"), "new sandbox only");
    const auto digest = sha(src);
    const bool placed = mode != "identity";
    const bool edited = mode == "deleted";
    const auto linkedFile = d.filePath("linked.json");
    const auto pre = d.filePath("edited.gsw");
    QString err, id, peer, workHash, peerHash, linkedHash, editHash;
    QMap<QString,QString> otherScans;
    {
        WorkspaceDocument original;
        check(original.createUntitled(d.filePath("work"),"Survey",&err),err);
        adopt(original,fmt,src);
        id = original.activeSceneId();
        const auto parent = find(original,id);
        check(parent.vertexCount == 6, "imported count");
        verifyOrigin(parent,fmt,digest,true);
        workHash = sha(parent.path);
        for (const auto &o : original.sceneObjects())
            if (o.id != id) otherScans.insert(o.id,sha(o.path));
        QFile f(d.filePath("peer.ply"));
        const QByteArray bytes = "ply\nformat ascii 1.0\nelement vertex 2\nproperty double x\n"
                                 "property double y\nproperty double z\nend_header\n0 0 0\n1 1 1\n";
        check(f.open(QIODevice::WriteOnly|QIODevice::NewOnly) && f.write(bytes)==bytes.size(),"peer file");
        f.close();
        peerHash = sha(f.fileName());
        check(original.addScenePath(f.fileName(),&err),err);
        peer = original.activeSceneId();
        check(peer != id && original.setSceneTransform({-1,3,0},QQuaternion(),&err),err);
        check(original.activateSceneObject(id),"select parent");
        if (placed) check(original.setSceneTransform({11,-7,3},QQuaternion::fromAxisAndAngle(0,0,1,90),
                                                     {2,.5f,1.5f},&err),err);
        check(original.save(linkedFile,&err),"linked save: "+err);
        linkedHash = sha(linkedFile);
    }
    WorkspaceDocument linked, packed;
    check(linked.load(linkedFile,&err),"linked open: "+err);
    const auto parent = find(linked,id);
    const auto before = linked.sceneCollectionJson();
    const auto dirty = linked.isModified();
    const auto req = requestFor(linked,parent);
    const auto held = parent.path+".held";
    QTemporaryDir failed(QDir(linked.rootPath()).filePath("cloud-crop-XXXXXX"));
    check(failed.isValid() && QFile::rename(parent.path,held),"hold synthetic work PLY");
    auto failure = crop::runIsolated(req,{},QDir(failed.path()),"en_US",{});
    WorkspaceDocument missing;
    QString why;
    const bool openedMissing = missing.load(linkedFile,&why);
    const auto refused = d.filePath("missing.gsw");
    const bool savedMissing = linked.save(refused,&why);
    check(QFile::rename(held,parent.path),"restore work PLY");
    check(openedMissing == (fmt != "e57") && !savedMissing && !why.isEmpty() && !QFileInfo::exists(refused),
          "missing-source policy " + QString::number(openedMissing) + "/" + QString::number(savedMissing));
    if (openedMissing) check(find(missing,id).path == parent.path, "unresolved link retained");
    check(!failure.ok && !failure.cancelled && !failure.error.isEmpty() &&
          linked.sceneCollectionJson()==before && linked.isModified()==dirty && sha(parent.path)==workHash &&
          sha(linkedFile)==linkedHash,"missing working file");
    if (!parent.lasCloud.isEmpty()) {
        const auto blob = lidar::companion(parent.path);
        QTemporaryDir stage(QDir(linked.rootPath()).filePath("cloud-crop-XXXXXX"));
        check(stage.isValid() && QFile::rename(blob,blob+".held"), "hold synthetic LAS pair");
        const auto noRaw = crop::runIsolated(req,{},QDir(stage.path()),"en_US",{});
        check(QFile::rename(blob+".held",blob) && sha(blob)==digest && !noRaw.ok &&
              !noRaw.error.isEmpty() && !noRaw.cancelled && linked.sceneCollectionJson()==before,"absent companion");
    }
    QBitArray mask;
    if (edited) {
        mask.resize(6);
        mask.setBit(1);
        ScenePointEditSnapshot edit{id,parent.path,mask,req.loadedBytes,req.loadedModifiedMs};
        check(!linked.saveWithScenePointEdits({edit},[&]{return linked.save({},&err);},&err) &&
              !err.isEmpty() && linked.sceneCollectionJson()==before && linked.isModified()==dirty &&
              sha(linkedFile)==linkedHash,"reject legacy point-edit save");
        err.clear();
        check(linked.saveWithScenePointEdits({edit},[&]{return linked.save(pre,&err);},&err),"edit save: "+err);
        editHash = sha(pre);
        check(packed.load(pre,&err),"edit reopen: "+err);
    }
    auto &doc = edited ? packed : linked;
    const auto original = find(doc,id);
    check(doc.activeSceneId()==id && original.savedDeletion==mask && sha(original.path)==workHash,
          "initial restored selection and mask");
    const auto ids = cropLayers(doc,id);
    const auto baseline = observe(doc,ids,fmt,digest);
    check(doc.activateSceneObject(peer) && doc.setSceneTransform({5,1,-3},QQuaternion(),&err) &&
          observe(doc,ids,fmt,digest)==baseline,"peer must not move tiles");
    check(doc.setSceneTransform({-1,3,0},QQuaternion(),&err) && doc.activateSceneObject(ids[1]),err);
    auto verify = [&](const WorkspaceDocument &w) {
        auto p = find(w,id), other = find(w,peer);
        check(p.savedDeletion==mask && sha(p.path)==workHash && p.translation==parent.translation &&
              p.rotation==parent.rotation && p.scale==parent.scale && w.activeSceneId()==ids[1] &&
              w.sceneObjects().size()==4+otherScans.size(),"preserve parent and selection");
        check(sha(other.path)==peerHash && other.translation==QVector3D(-1,3,0) &&
              other.rotation==QQuaternion() && other.scale==QVector3D(1,1,1),"independent peer");
        for (auto it=otherScans.cbegin();it!=otherScans.cend();++it) {
            const auto o = find(w,it.key());
            check(sha(o.path)==it.value() && o.translation.isNull() && o.rotation==QQuaternion() &&
                  o.scale==QVector3D(1,1,1),"other E57 station");
        }
    };
    verify(doc);
    WorkspaceDocument relinked;
    if (!edited) {
        const auto copy = d.filePath("cropped.json");
        check(doc.save(copy,&err) && relinked.load(copy,&err),"linked crop reopen: "+err);
        verify(relinked);
        check(observe(relinked,ids,fmt,digest)==baseline,"linked crop equality");
    }
    const auto output = d.filePath("cropped.gsw");
    auto &ready = edited ? doc : relinked;
    check(ready.save(output,&err),"package save: "+err);
    const auto moved = d.filePath("moved/別名 コピー.gsw");
    check(QFile::copy(output,moved) && sha(output)==sha(moved),"package move");
    WorkspaceDocument reopened;
    check(reopened.load(moved,&err),"moved package open: "+err);
    verify(reopened);
    for (const auto &o : reopened.sceneObjects())
        check(QFileInfo(o.path).canonicalFilePath().startsWith(QDir(reopened.rootPath()).canonicalPath()+"/"),
              "package must own all layers");
    check(observe(reopened,ids,fmt,digest,&d)==baseline,"moved crop equality");
    check(sha(parent.path)==workHash && sha(src)==digest && sha(linkedFile)==linkedHash &&
          (!edited || sha(pre)==editHash) && sha(output)==sha(moved),"originals unchanged");
    // Separate disposable copy: a successful newer save invalidates the other session's revision.
    const auto trial = d.filePath("conflict.gsw"), retry = d.filePath("retry.gsw");
    WorkspaceDocument earlier, later;
    check(QFile::copy(output,trial) && earlier.load(trial,&err) && later.load(trial,&err),
          "two sessions: "+err);
    const auto oldHash = sha(trial);
    check(later.save({},&err),"new revision: "+err);
    const auto newer = sha(trial);
    const auto state = earlier.sceneCollectionJson();
    check(oldHash!=newer && !earlier.save({},&err) && !err.isEmpty() && sha(trial)==newer &&
          earlier.sceneCollectionJson()==state,"revision conflict must not overwrite");
    err.clear();
    WorkspaceDocument recovered;
    check(earlier.save(retry,&err) && recovered.load(retry,&err) && sha(trial)==newer,
          "retry Save As: "+err);
    verify(recovered);
    check(observe(recovered,ids,fmt,digest)==baseline && sha(src)==digest && sha(linkedFile)==linkedHash &&
          sha(parent.path)==workHash && (!edited || sha(pre)==editHash) && sha(output)==sha(moved),
          "retry contents");
    return baseline;
}
} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc,argv);
    const auto args = app.arguments();
    if (argc==3 && args[1]=="--internal-cloud-crop") return crop::workerMain(args[2]);
    if (argc==3 && args[1]=="--internal-las-transaction") return lidar::workerMain(args[2]);
    if (argc!=5) return 1;
    try {
        const auto summary = run(args[1],args[2],QDir(args[3]),args[4]);
        puts(QJsonDocument(summary).toJson(QJsonDocument::Compact).constData());
        return 0;
    } catch (const std::exception &e) {
        fprintf(stderr,"%s\n",e.what());
        return 2;
    }
}
