// SPDX-License-Identifier: MIT
// QtCore/Gui, no windows. Inputs from the companion RC90 generator only.
#include "PlyPointCloudLoader.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <cstdio>

using namespace gsw;
namespace {
#define CHECK(x) do { if (!(x)) { qCritical()<<__LINE__<<#x; return false; } } while(false)
using Loader=PlyPointCloudLoader;
constexpr qint64 stamp=1700000000000LL;
QString hashFile(const QString &path) {
    QFile f(path);
    QCryptographicHash h(QCryptographicHash::Sha256);
    if(!f.open(QIODevice::ReadOnly) || !h.addData(&f) || f.pos()!=f.size()) return {};
    return QString::fromLatin1(h.result().toHex());
}
bool put(const QString &path,const QByteArray &bytes) {
    QFile f(path);
    CHECK(f.open(QIODevice::WriteOnly | QIODevice::NewOnly));
    CHECK(f.write(bytes)==bytes.size() && f.flush());
    CHECK(f.setFileTime(QDateTime::fromMSecsSinceEpoch(stamp),QFileDevice::FileModificationTime));
    f.close();
    return QFileInfo(path).lastModified().toMSecsSinceEpoch()==stamp;
}
PointCloudData paged(const QString &path,const LoaderResourcePolicy &p={}) {
    return Loader::load(path,Loader::DefaultMaximumPreviewPoints,1,
        Loader::DefaultMaximumResidentMeshVertices,Loader::DefaultMaximumResidentMeshFaces,
        Loader::DefaultMaximumResidentMeshBytes,p);
}
QJsonObject snapshot(const PointCloudData &d) {
    if(!d.isValid() || !d.pointCache.isValid()) return {};
    const auto root=PointCloudCache::readNode(d.pointCache,d.pointCache.rootNode);
    if(!root.isValid())return {};
    auto v=root.vertices.first();
    return {{"frame",sceneCoordinateInfoToJson(d.coordinates)},
        {"first_rgb_code",QJsonArray{v.red,v.green,v.blue,v.intensityCode}},
        {"points",d.pointCache.fullPointCount},{"payload",hashFile(d.pointCache.dataPath)}};
}
bool inputs(const QDir &src,bool binary,QByteArray &a,QByteArray &b) {
    if(binary) {
        QFile one(src.filePath("station.ply")),two(src.filePath("text.ply"));
        CHECK(one.size()>two.size()+12 && one.size()<600000 && two.size()>500000);
        CHECK(one.open(QIODevice::ReadOnly) && two.open(QIODevice::ReadOnly));
        a=one.readAll();b=two.readAll();
        const auto pos=b.indexOf("end_header\n");
        CHECK(pos>0 && pos<4096);
        b.insert(pos,"comment "+QByteArray(a.size()-b.size()-9,'p')+"\n");
    } else {
        const QByteArray h="ply\nformat ascii 1.0\ncomment unit m\nelement vertex 2\n"
            "property double x\nproperty double y\nproperty double z\nproperty uchar red\n"
            "property uchar green\nproperty uchar blue\nproperty uchar gsw_point_intensity_code\nend_header\n";
        a=h+"1 0 0 255 0 0 0\n2 0 0 255 0 0 1\n";
        b=h+"8 0 0 0 0 255 1\n9 0 0 0 0 255 0\n";
    }
    return a!=b && a.size()==b.size();
}
[[maybe_unused]] bool baseline(const QDir &src,bool binary,QJsonObject &out) {
    QTemporaryDir td;
    CHECK(td.isValid());
    QDir d(td.path());
    const auto p=d.filePath("測量 Case.ply"), old=p+".retained",ref=d.filePath("fresh.ply");
    QByteArray a,b;
    CHECK(inputs(src,binary,a,b));
    CHECK(put(p,a) && put(ref,b));
    const auto ha=hashFile(p), hb=hashFile(ref);
    CHECK(!ha.isEmpty() && !hb.isEmpty() && ha!=hb);
    const auto first=paged(p), truth=paged(ref);
    CHECK(first.isValid() && truth.isValid() && snapshot(first)!=snapshot(truth));
    CHECK(paged(p).pointCache.dataPath==first.pointCache.dataPath);
    CHECK(QFile::rename(p,old) && put(p,b));
    const auto reopened=paged(p);
    CHECK(reopened.isValid() && reopened.pointCache.dataPath==first.pointCache.dataPath);
    const auto before=snapshot(first),cached=snapshot(reopened),fresh=snapshot(truth);
    CHECK(!cached.isEmpty() && cached["payload"]==before["payload"] && cached["payload"]!=fresh["payload"]);
    CHECK(ha==hashFile(old) && hb==hashFile(p) && hb==hashFile(ref));
    out={{"before",before},{"ordinary_reopen",cached},{"new_path_control",fresh},
         {"old_sha",ha},{"new_sha",hb},{"same_length",a.size()},{"mtime_ms",stamp}};
    return true;
}
}
#ifdef RC92_CHECKS
#include "rc92-ply-cache-refresh-2026-12-28-checks.inc"
#else
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    if(argc!=2)return 2;
    QDir src(app.arguments()[1]);
    QJsonObject ascii,binary;
    if(!baseline(src,false,ascii)||!baseline(src,true,binary))return 1;
    const QJsonObject record{{"ascii",ascii},{"binary",binary}};
    std::puts(QJsonDocument(record).toJson(QJsonDocument::Compact).constData());
}
#endif
