// SPDX-License-Identifier: MIT
// Use only in an empty test root. Generate two complete revisions via the
// official Writer. The versions intentionally share station metadata.
#include "E57Import.h"
#include "ModelExport.h"
#include "SourceCropPartition.h"
#include "WorkspaceDocument.h"
#include <E57SimpleWriter.h>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <cstdio>
#include <ctime>
#include <vector>
using namespace gsw;
namespace {
QString error;
#define REQUIRE(x) do { if (!(x)) { qCritical() << __LINE__ << #x << error; return false; } } while (false)

QString sum(const QString &path) {
    QFile f(path);
    QCryptographicHash h(QCryptographicHash::Sha256);
    if (!f.open(QIODevice::ReadOnly) || !h.addData(&f) || f.pos() != f.size()) return {};
    return QString::fromLatin1(h.result().toHex());
}

bool writeScan(const QString &path, int n, bool revision) {
    REQUIRE(!QFileInfo::exists(path));
    e57::WriterOptions options;
    options.guid = "{00000000-0000-4000-8000-000000000088}";
    e57::Writer w(path.toUtf8().toStdString(), options);
    for (int j = 0; j != 3; ++j) {
        e57::Data3D s;
        s.name = "測站 A";
        s.guid = "{00000000-0000-4000-8000-00000000000" + std::to_string(j+1) + "}";
        s.pointCount = n;
        s.pose.translation.x = 650000.125 + j;
        s.pose.translation.y = -4500000.25;
        auto &f = s.pointFields;
        f.cartesianXField = f.cartesianYField = f.cartesianZField = true;
        f.intensityField = f.isIntensityInvalidField = true;
        f.colorRedField = f.colorGreenField = f.colorBlueField = f.isColorInvalidField = true;
        f.pointRangeNodeType = f.intensityNodeType = e57::NumericalNodeType::Double;
        s.colorLimits.colorRedMaximum = s.colorLimits.colorGreenMaximum = s.colorLimits.colorBlueMaximum = 65535.;
        s.intensityLimits.intensityMaximum = 512.;
        std::vector<double> x(n), y(n), z(n), intensity(n);
        std::vector<uint16_t> r(n), g(n), b(n);
        std::vector<int8_t> noColor(n), noIntensity(n);
        for (int i = 0; i < n; ++i) {
            x[i] = (i%259) * .125;
            y[i] = (i/259) * .25;
            z[i] = 1.00000000004 + (i%7);
            intensity[i] = (i%127) * .5;
            r[i] = i%65536; g[i] = (i*17)%65536; b[i] = (i*51)%65536;
            noColor[i] = i%23 == 2;
            noIntensity[i] = i%16 == 3;
        }
        if (!j && revision) x[n/2] += .0625;
        e57::Data3DPointsDouble p;
        p.cartesianX=x.data(); p.cartesianY=y.data(); p.cartesianZ=z.data();
        p.colorRed=r.data(); p.colorGreen=g.data(); p.colorBlue=b.data();
        p.intensity=intensity.data(); p.isColorInvalid=noColor.data(); p.isIntensityInvalid=noIntensity.data();
        w.WriteData3DData(s,p);
    }
    return w.Close();
}
bool init(QDir dir) {
    REQUIRE(dir.mkdir("sessions") && dir.mkdir("linked") && dir.mkpath("linked/work"));
    REQUIRE(qputenv("GSW_UNTITLED_ROOT", dir.filePath("sessions").toUtf8()));
    return true;
}
bool intact(const WorkspaceDocument &d, bool bound) {
    const auto objs=d.sceneObjects();
    const auto list=d.sceneCollectionJson()["objects"].toArray();
    REQUIRE(objs.size()==list.size() && !objs.isEmpty());
    for (int i=0; i<list.size(); ++i) {
        const auto o=list[i].toObject();
        REQUIRE(o["e57Station"]==objs[i].e57Station && !objs[i].e57Station.isEmpty());
        REQUIRE(o.contains("e57PlySha256")==bound);
        if(bound) REQUIRE(o["e57PlySha256"].toString()==sum(objs[i].path));
    }
    return true;
}
bool swapIn(const QString &path,const QString &other) {
    REQUIRE(QFileInfo(path).size()==QFileInfo(other).size() && sum(path)!=sum(other));
    REQUIRE(QFile::rename(path,path+".original") && QFile::copy(other,path));
    return true;
}
bool swapBack(const QString &path,const QString &tag) {
    REQUIRE(QFile::rename(path,path+tag) && QFile::rename(path+".original",path));
    return true;
}
// A contradictory QA archive for the read path. The RC87 archive writer
// preserves additional JSON fields but does not know the new field. Its
// input consists only of these generated E57 layers, in a fresh directory.
bool makeContradiction(const QDir &dir, const WorkspaceDocument &doc, const QString &original) {
    auto state=QJsonDocument::fromJson(doc.recoveryManifestJson()).object();
    auto collection=state["sceneCollection"].toObject();
    auto objects=collection["objects"].toArray();
    auto layer=objects[0].toObject();
    REQUIRE(!layer.contains("e57PlySha256"));
    layer["e57PlySha256"]=original;
    objects[0]=layer;
    collection["objects"]=objects;
    state["sceneCollection"]=collection;
    const auto root=dir.filePath("conflict-work"), path=dir.filePath("conflict.gsw");
    QJsonObject published;
    REQUIRE(dir.mkdir(root) && !QFile::exists(path));
    REQUIRE(portable::save(path,doc.rootPath(),doc.workingManifestPath(),state,{},root,&published,&error));
    return true;
}
bool check(QDir d, bool candidate, const QDir &prior, QJsonObject &report) {
    REQUIRE(init(d) && d.mkdir("other"));
    const auto src=d.filePath("station.e57"), other=d.filePath("other/station.e57");
    REQUIRE(writeScan(src,8,false) && writeScan(other,8,true));
    const auto a=sum(src), b=sum(other);
    REQUIRE(!a.isEmpty() && !b.isEmpty() && a!=b);
    WorkspaceDocument doc;
    REQUIRE(doc.create(d.filePath("linked/work"),&error));
    auto r=readE57Stations(src,doc.rootPath()), s=readE57Stations(other,d.filePath("other"));
    REQUIRE(r.stage && s.stage && r.layers.size()==3 && s.layers.size()==3);
    const auto p=r.layers[0].path, alt=s.layers[0].path;
    const auto expected=sum(p), replacement=sum(alt);
    REQUIRE(expected!=replacement && QFileInfo(p).size()==QFileInfo(alt).size());
    REQUIRE(r.layers[0].station==s.layers[0].station);
    for(int i:{1,2}) REQUIRE(sum(r.layers[i].path)==sum(s.layers[i].path));
    REQUIRE(QFile::copy(alt,d.filePath("other-version.ply")));
    if(candidate) {
        REQUIRE(swapIn(p,alt) && !doc.adoptE57Stations(r.layers,false,true,&error));
        REQUIRE(doc.sceneObjects().isEmpty() && swapBack(p,".early"));
    }
    REQUIRE(doc.adoptE57Stations(r.layers,false,true,&error) && intact(doc,candidate));
    r.stage->setAutoRemove(false);
    const auto layers=doc.sceneObjects();
    REQUIRE(doc.activateSceneObject(layers[1].id) && doc.setSceneObjectVisibility({layers[0].id},false));
    const auto manifest=d.filePath("linked/scan.gsw.json");
    REQUIRE(doc.saveManifest(manifest,&error));
    const auto savedManifest=sum(manifest);
    const auto archive=d.filePath("good.gsw");
    WorkspaceDocument live;
    REQUIRE(live.load(manifest,&error) && live.save(archive,&error) && intact(live,candidate));
    const auto oldPackage=sum(archive);
    const auto livePath=live.sceneObjects()[0].path;
    const auto rejected=d.filePath("retry.gsw");
    REQUIRE(swapIn(p,alt));
    WorkspaceDocument read;
    REQUIRE(read.load(archive,&error));
    const auto old=read.sceneCollectionJson();
    const auto opened=read.load(manifest,&error);
    const auto packed=doc.save(rejected,&error);
    REQUIRE(opened==!candidate && packed==!candidate);
    if (candidate) {
        REQUIRE(!QFileInfo::exists(rejected) && read.sceneCollectionJson()==old && read.projectFilePath()==archive);
        REQUIRE(!doc.saveManifest({},&error) && sum(manifest)==savedManifest);
        REQUIRE(swapIn(livePath,alt));
        const auto state=live.sceneCollectionJson();
        REQUIRE(!live.save({},&error) && sum(archive)==oldPackage && state==live.sceneCollectionJson());
        REQUIRE(!live.reloadWorkingState(&error) && state==live.sceneCollectionJson());
        REQUIRE(swapBack(livePath,".late") && sum(livePath)==expected);
    } else {
        REQUIRE(sum(read.sceneObjects()[0].path)==replacement);
        REQUIRE(makeContradiction(d,read,expected));
        WorkspaceDocument bad;
        REQUIRE(bad.load(rejected,&error) && sum(bad.sceneObjects()[0].path)==replacement);
    }
    REQUIRE(swapBack(p,".late") && sum(p)==expected && sum(alt)==replacement);
    REQUIRE(sum(manifest)==savedManifest && sum(archive)==oldPackage);
    report={{"source_sha256",a},{"revision_sha256",b},{"station_sha256",expected},
            {"replacement_sha256",replacement},{"ply_bytes",QFileInfo(p).size()},
            {"opened_swapped",opened},{"packed_swapped",packed}};
    if(candidate) {
        // Same target after a refused save, and a linked tree moved as a unit.
        REQUIRE(doc.save(rejected,&error) && intact(doc,true));
        REQUIRE(d.rename("linked","移動") && QFile::rename(src,src+".archive"));
        WorkspaceDocument moved;
        REQUIRE(moved.load(d.filePath("移動/scan.gsw.json"),&error) && intact(moved,true));
        REQUIRE(moved.activeSceneId()==layers[1].id && !moved.sceneObjects()[0].visible);
        REQUIRE(moved.finalizeDataMigration(&error) && !moved.hasPendingDataMigration() && intact(moved,true));
        WorkspaceDocument migrated;
        REQUIRE(migrated.load(moved.projectFilePath(),&error) && intact(migrated,true));
        const auto relocated=moved.sceneObjects()[0].path;
        REQUIRE(swapIn(relocated,alt) && !migrated.saveManifest({},&error));
        REQUIRE(swapBack(relocated,".relocated") && migrated.saveManifest({},&error));
        // Verify that cancellations leave the old target and live document intact.
        const auto activeState=live.sceneCollectionJson();
        bool didCancel=false;
        live.setPackageProgress([&](qint64 a,qint64 b){ if(a>0 && a<b) didCancel=true; return !didCancel; });
        REQUIRE(!live.save({},&error) && didCancel && sum(archive)==oldPackage && live.sceneCollectionJson()==activeState);
        live.setPackageProgress({});
        REQUIRE(live.save({},&error) && intact(live,true));
        const auto saved=sum(archive);
        bool stopped=false;
        const auto untouched=read.sceneCollectionJson();
        read.setPackageProgress([&](qint64 a,qint64 b){ if(a>0 && a<b) stopped=true; return !stopped; });
        REQUIRE(!read.load(archive,&error) && stopped && untouched==read.sceneCollectionJson() && saved==sum(archive));
        read.setPackageProgress({});
        REQUIRE(read.load(archive,&error) && intact(read,true));
        const auto archiveConflict=prior.filePath("conflict.gsw");
        const auto wrongSha=sum(archiveConflict);
        const auto previouslyOpen=read.sceneCollectionJson();
        REQUIRE(!wrongSha.isEmpty() && !read.load(archiveConflict,&error));
        REQUIRE(read.projectFilePath()==archive && read.sceneCollectionJson()==previouslyOpen);
        REQUIRE(sum(archiveConflict)==wrongSha);
        report["archive_payload_mismatch_refused"]=true;
        // An explicitly present but unusable identity cannot mean "legacy".
        const auto manifestState=QJsonDocument::fromJson(migrated.recoveryManifestJson()).object();
        int refused=0;
        for (const QJsonValue &bad: QJsonArray{QJsonValue::Null, QString(), QString("bad"), replacement}) {
            auto state=manifestState;
            auto collection=state["sceneCollection"].toObject();
            auto objects=collection["objects"].toArray();
            auto entry=objects[0].toObject();
            entry["e57PlySha256"]=bad;
            objects[0]=entry;
            collection["objects"]=objects;
            state["sceneCollection"]=collection;
            QFile out(d.filePath(QString::number(refused)+".gsw.json"));
            const auto bytes=QJsonDocument(state).toJson();
            REQUIRE(out.open(QIODevice::WriteOnly|QIODevice::NewOnly) && out.write(bytes)==bytes.size());
            out.close();
            REQUIRE(!read.load(out.fileName(),&error) && read.sceneCollectionJson()==previouslyOpen);
            ++refused;
        }
        report["bad_present_links_refused"]=refused;
        // A filtered derivative has its own identity. No source digest is copied.
        const auto o=read.sceneObjects()[0];
        ModelExportOptions opt;
        opt.sourcePath=o.path;
        opt.destinationPath=d.filePath("retained.ply");
        opt.surveySource=o.e57Station;
        opt.deletedVertices=QBitArray(o.vertexCount);
        opt.deletedVertices.setBit(2);
        const auto out=exportModelFile(opt);
        REQUIRE(out.success && read.addScenePath(opt.destinationPath,&error) && intact(read,true));
        REQUIRE(sum(o.path)==expected && sum(opt.destinationPath)!=expected && read.sceneObjects().last().vertexCount==7);
        const auto derived=d.filePath("derived.gsw");
        REQUIRE(read.save(derived,&error) && read.load(derived,&error) && intact(read,true));
        REQUIRE(read.sceneObjects().size()==4 && sum(read.sceneObjects()[0].path)==expected);
        REQUIRE(sum(read.sceneObjects()[3].path)==sum(opt.destinationPath));
        report["derivative_sha256"]=sum(opt.destinationPath);
        // The native full-source crop emits its own annotated station PLY.
        const auto parent=read.sceneObjects()[0];
        REQUIRE(read.activateSceneObject(parent.id));
        const QDir tiles(QDir(read.rootPath()).filePath("tiles"));
        REQUIRE(QDir(read.rootPath()).mkdir("tiles"));
        QTemporaryDir spool;
        REQUIRE(spool.isValid());
        crop::Request req;
        req.source=parent.path;
        req.region.low={650000.,-4500001.,0.};
        req.region.high={650000.6,-4499999.,10.};
        crop::Partition part(req,QDir(spool.path()),{});
        try { crop::cropPly(req,tiles,part,{}); }
        catch(const crop::Error &e) { qCritical()<<e.text; return false; }
        REQUIRE(part.buckets().size()==1);
        const auto &bucket=part.buckets().cbegin().value();
        REQUIRE(bucket.count==4 && bucket.validIntensity==3);
        SceneObject tile;
        tile.path=tiles.filePath("crop.ply");
        tile.vertexCount=bucket.count;
        tile.e57Station=parent.e57Station;
        tile.e57Station["cropTile"]="crop.ply";
        tile.e57Station["pointCount"]=bucket.count;
        tile.e57Station["validIntensityCount"]=bucket.validIntensity;
        const auto hash=sum(tile.path);
        REQUIRE(read.appendSourceCrop(parent.id,{tile},true,&error) && intact(read,true));
        const auto tiled=d.filePath("tile.gsw");
        REQUIRE(read.save(tiled,&error) && read.load(tiled,&error) && intact(read,true));
        REQUIRE(read.sceneObjects().size()==5 && sum(read.sceneObjects()[0].path)==expected);
        REQUIRE(hash!=expected && hash!=sum(opt.destinationPath) && sum(read.sceneObjects()[4].path)==hash);
        report["tile_sha256"]=hash;
        // Two genuine RC87 documents, one of which cannot prove historical bytes.
        for(const auto &name:QStringList{"good.gsw","retry.gsw","linked/scan.gsw.json"}) {
            WorkspaceDocument legacy;
            const auto savedFile=prior.filePath(name);
            const auto before=sum(savedFile);
            REQUIRE(legacy.load(savedFile,&error) && intact(legacy,false));
            const auto version=sum(legacy.sceneObjects()[0].path);
            REQUIRE(version==(name=="retry.gsw"?replacement:expected));
            const auto newFile=d.filePath("legacy-"+QFileInfo(name).fileName()+".gsw");
            REQUIRE(legacy.save(newFile,&error) && legacy.load(newFile,&error) && intact(legacy,false));
            REQUIRE(sum(savedFile)==before && sum(legacy.sceneObjects()[0].path)==version);
        }
        REQUIRE(sum(src+".archive")==a);
        report["legacy_unbound"]=3;
        report["cancel_save_open_retry"]=true;
        report["linked_migration_retry"]=true;
    } else REQUIRE(sum(src)==a);
    REQUIRE(sum(other)==b);
    return true;
}
bool bench(int n, bool candidate, QJsonObject &result) {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid() && n>0 && n<=131072);
    QDir d(tmp.path());
    REQUIRE(init(d));
    const auto path=d.filePath("station.e57"), root=d.filePath("linked/work");
    REQUIRE(writeScan(path,n,false));
    const auto a=sum(path);
    WorkspaceDocument doc;
    REQUIRE(!a.isEmpty() && doc.create(root,&error));
    QElapsedTimer clock;
    clock.start();
    auto cpu=std::clock();
    auto timing=[&](const char *phase) {
        const auto us=clock.nsecsElapsed()/1000;
        const auto ticks=std::clock();
        result[phase]=QJsonArray{us,qint64((ticks-cpu)*1000000/CLOCKS_PER_SEC)};
        cpu=std::clock();
        clock.restart();
    };
    auto r=readE57Stations(path,doc.rootPath());
    timing("reader");
    REQUIRE(r.stage && doc.adoptE57Stations(r.layers,false,true,&error));
    r.stage->setAutoRemove(false);
    timing("adopt");
    const auto manifest=d.filePath("linked/workflow.gsw.json");
    REQUIRE(doc.saveManifest(manifest,&error));
    timing("save_link");
    WorkspaceDocument linked;
    REQUIRE(linked.load(manifest,&error));
    timing("open_link");
    const auto portable=d.filePath("bench.gsw");
    REQUIRE(linked.save(portable,&error));
    timing("save_pack");
    WorkspaceDocument decoded;
    REQUIRE(decoded.load(portable,&error));
    timing("open_pack");
    REQUIRE(decoded.save({},&error));
    timing("resave_pack");
    REQUIRE(sum(path)==a && intact(decoded,candidate) && decoded.sceneObjects().size()==3);
    QJsonArray sums;
    qint64 bytes=0;
    for (int i=0; i<3; ++i) {
        const auto &l=r.layers[i];
        const auto layer=decoded.sceneObjects()[i];
        REQUIRE(layer.vertexCount==n && layer.e57Station==l.station && sum(layer.path)==sum(l.path));
        sums.append(sum(layer.path));
        bytes+=QFileInfo(layer.path).size();
    }
    result["sha256"]=sums;
    result["bytes"]=bytes;
    result["source_sha256"]=a;
    return true;
}
} // namespace
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    auto args=app.arguments();
    if (argc<4 || (args[1]!="rc87" && args[1]!="candidate")) return 2;
    const bool candidate=args[1]=="candidate";
    QJsonObject report;
    if(args[2]=="bench" && argc==4) {
        if(!bench(args[3].toInt(),candidate,report)) return 1;
    } else if(args[2]=="check" && argc==5) {
        QDir root(QFileInfo(args[3]).absoluteFilePath());
        if(!root.exists() || !root.isEmpty() || !check(root,candidate,QDir(QFileInfo(args[4]).absoluteFilePath()),report))return 1;
    } else return 2;
    std::puts(QJsonDocument(report).toJson(QJsonDocument::Compact).constData());
}
