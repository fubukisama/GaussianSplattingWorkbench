// SPDX-License-Identifier: MIT
// Linux benchmark based on the RC88 Writer fixture. Run the RC88 check separately.
#include "E57Import.h"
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
#include <sys/resource.h>
#ifdef RC89_PROFILE
#include <openssl/evp.h>
#include <map>
#include <memory>
// Diagnostic executable only. GNU ld measures every actual Qt update in
// the selected stages. All bytes are passed through unchanged exactly once.
static bool observe=false;
static qint64 bytesSeen=0, updateNs=0;
static std::map<qsizetype,int> sizes;
extern "C" void __real__ZN18QCryptographicHash7addDataE14QByteArrayView(QCryptographicHash *, QByteArrayView);
extern "C" void __wrap__ZN18QCryptographicHash7addDataE14QByteArrayView(QCryptographicHash *hash, QByteArrayView v) {
    if (!observe) return __real__ZN18QCryptographicHash7addDataE14QByteArrayView(hash,v);
    QElapsedTimer t;
    t.start();
    __real__ZN18QCryptographicHash7addDataE14QByteArrayView(hash,v);
    updateNs+=t.nsecsElapsed();
    bytesSeen+=v.size();
    ++sizes[v.size()];
}
static void saveCounters(const char *phase,QJsonObject &out) {
    QJsonObject counts;
    for (auto [k,n] : sizes) counts[QString::number(k)]=n;
    out[QString(phase)+"_qt"] = QJsonObject{{"bytes",bytesSeen},{"ns",updateNs},{"block_counts",counts}};
    bytesSeen=updateNs=0;
    sizes.clear();
}
#endif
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

bool writeScan(const QString &path, int n, bool revision, int stations) {
    REQUIRE(!QFileInfo::exists(path));
    e57::WriterOptions options;
    options.guid = "{00000000-0000-4000-8000-000000000088}";
    e57::Writer w(path.toUtf8().toStdString(), options);
    for (int j = 0; j != stations; ++j) {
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
qint64 peak() {
    rusage usage{};
    if (getrusage(RUSAGE_SELF,&usage)!=0) std::abort();
    return usage.ru_maxrss;
}

#ifdef RC89_PROFILE
// Re-read the same actual unmodified PLYs, with identical QFile blocks.
// Read-only is an I/O control, never an acceptance path.
bool profileBlocks(const QList<E57Layer> &layers, QJsonObject &report) {
    QJsonArray all;
    for (int size : {64*1024,512*1024}) {
        QByteArray buf(size,Qt::Uninitialized);
        for (int rep=0;rep<3;++rep) {
            for (int k=0;k<3;++k) {
                const int mode=(rep+k)%3;
                qint64 total=0;
                auto cpu=std::clock();
                QElapsedTimer t;
                t.start();
                for (const auto &layer:layers) {
                    QFile in(layer.path);
                    REQUIRE(in.open(QIODevice::ReadOnly));
                    QCryptographicHash hash(QCryptographicHash::Sha256);
                    std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> ctx(nullptr,EVP_MD_CTX_free);
                    if(mode==2) {
                        ctx.reset(EVP_MD_CTX_new());
                        REQUIRE(ctx && EVP_DigestInit_ex(ctx.get(),EVP_sha256(),nullptr)==1);
                    }
                    while (!in.atEnd()) {
                        const auto n=in.read(buf.data(),size);
                        REQUIRE(n>0);
                        total+=n;
                        if(mode==1) hash.addData(QByteArrayView(buf.constData(),n));
                        if(mode==2) REQUIRE(EVP_DigestUpdate(ctx.get(),buf.constData(),size_t(n))==1);
                    }
                    REQUIRE(in.pos()==in.size() && !in.error());
                    if(mode==1) REQUIRE(hash.result().toHex()==layer.plySha256.toLatin1());
                    if(mode==2) {
                        unsigned char digest[EVP_MAX_MD_SIZE];
                        unsigned int len=0;
                        REQUIRE(EVP_DigestFinal_ex(ctx.get(),digest,&len)==1 && len==32);
                        REQUIRE(QByteArray(reinterpret_cast<const char*>(digest),len).toHex()==layer.plySha256.toLatin1());
                    }
                }
                const auto us=t.nsecsElapsed()/1000;
                const auto elapsed=qint64((std::clock()-cpu)*1000000/CLOCKS_PER_SEC);
                all.append(QJsonObject{{"block",size},{"rep",rep},{"mode",mode},{"bytes",total},
                                       {"wall_cpu_us",QJsonArray{us,elapsed}}});
            }
        }
    }
    report["blocks"]=all;
    return true;
}
#endif
bool bench(int n, int stations, bool candidate, QJsonObject &result) {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid() && n>0 && n<=131072 && (stations==3 || stations==5));
    QDir d(tmp.path());
    REQUIRE(init(d));
    const auto path=d.filePath("station.e57"), root=d.filePath("linked/work");
    REQUIRE(writeScan(path,n,false,stations));
    const auto a=sum(path);
    WorkspaceDocument doc;
    REQUIRE(!a.isEmpty() && doc.create(root,&error));
    QElapsedTimer clock;
    QJsonObject rss;
#ifdef RC89_PROFILE
    observe=true;
#endif
    clock.start();
    auto cpu=std::clock();
    auto timing=[&](const char *phase) {
        const auto us=clock.nsecsElapsed()/1000;
        const auto ticks=std::clock();
        result[phase]=QJsonArray{us,qint64((ticks-cpu)*1000000/CLOCKS_PER_SEC)};
        rss[phase]=peak();
#ifdef RC89_PROFILE
        saveCounters(phase, result);
#endif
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
    result["peak_kib_after_phase"]=rss;
#ifdef RC89_PROFILE
    observe=false;
    REQUIRE(profileBlocks(r.layers,result));
#endif
    REQUIRE(sum(path)==a && intact(decoded,candidate) && decoded.sceneObjects().size()==stations);
    QJsonArray sums;
    qint64 bytes=0;
    for (int i=0; i<stations; ++i) {
        const auto &l=r.layers[i];
        const auto layer=decoded.sceneObjects()[i];
        REQUIRE(layer.vertexCount==n && layer.e57Station==l.station && sum(layer.path)==sum(l.path));
        sums.append(sum(layer.path));
        bytes+=QFileInfo(layer.path).size();
    }
    result["sha256"]=sums;
    result["bytes"]=bytes;
    result["source_sha256"]=a;
    result["peak_kib_including_checks"]=peak();
    return true;
}
} // namespace
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    const auto args=app.arguments();
    if (argc!=4 || (args[1]!="rc87" && args[1]!="bound")) return 2;
    QJsonObject result;
    if (!bench(args[2].toInt(),args[3].toInt(),args[1]=="bound",result)) return 1;
    result["process_peak_kib"]=peak();
    std::puts(QJsonDocument(result).toJson(QJsonDocument::Compact).constData());
}
