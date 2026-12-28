// SPDX-License-Identifier: MIT
// Use only a fresh directory. The E57 Writer follows the RC86 fixture.
#include "E57Import.h"
#include "TextPointImport.h"
#include <E57SimpleWriter.h>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QDebug>
#include <QtEndian>
#include <bit>
#include <vector>
using namespace gsw;
#define CHECK(expr) do { if (!(expr)) { qCritical()<<__LINE__<<#expr; return false; } } while(false)
namespace {
QByteArray sha(const QString &p) {
    QFile f(p);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    return f.open(QIODevice::ReadOnly) && hash.addData(&f) ? hash.result().toHex() : QByteArray{};
}
bool station(const QString &path,int n) {
    e57::WriterOptions opt;
    opt.guid="{00000000-0000-4000-8000-000000000090}";
    e57::Writer out(path.toStdString(),opt);
    e57::Data3D s;
    s.name="Scan 1";
    s.guid="{00000000-0000-4000-8000-000000000001}";
    s.pointCount=n;
    s.pose.translation.x=650000.125;
    s.pose.translation.y=-4500000.25;
    auto &f=s.pointFields;
    f.cartesianXField=f.cartesianYField=f.cartesianZField=true;
    f.intensityField=f.isIntensityInvalidField=true;
    f.colorRedField=f.colorGreenField=f.colorBlueField=f.isColorInvalidField=true;
    f.pointRangeNodeType=f.intensityNodeType=e57::NumericalNodeType::Double;
    s.colorLimits.colorRedMaximum=s.colorLimits.colorGreenMaximum=s.colorLimits.colorBlueMaximum=65535.;
    s.intensityLimits.intensityMaximum=512.;
    std::vector<double> x(n),y(n),z(n),a(n);
    std::vector<uint16_t> r(n),g(n),b(n);
    std::vector<int8_t> missing(n),blank(n);
    for (int i=0;i<n;++i) {
        x[i]=(i%259)*.125; y[i]=(i/259)*.25; z[i]=1.00000000004+i%7;
        a[i]=.5*(i%127); r[i]=i%65536; g[i]=(i*17)%65536; b[i]=(i*51)%65536;
        missing[i]=i%16==3; blank[i]=i%23==2;
    }
    e57::Data3DPointsDouble p;
    p.cartesianX=x.data(); p.cartesianY=y.data(); p.cartesianZ=z.data();
    p.colorRed=r.data(); p.colorGreen=g.data(); p.colorBlue=b.data();
    p.intensity=a.data(); p.isIntensityInvalid=missing.data(); p.isColorInvalid=blank.data();
    out.WriteData3DData(s,p);
    return out.Close();
}
bool create(const QDir &root,int n) {
    CHECK(root.mkdir(QString::number(n)));
    const QDir d(root.filePath(QString::number(n)));
    const auto csv=d.filePath("source.csv"), scan=d.filePath("source.e57");
    QFile text(csv), ordinary(d.filePath("plain.ply"));
    CHECK(text.open(QIODevice::WriteOnly|QIODevice::NewOnly));
    CHECK(ordinary.open(QIODevice::WriteOnly|QIODevice::NewOnly));
    QByteArray rows="X[mm],Y[mm],Z[mm],R,G,B,text_color_valid,intensity,intensity_valid\n";
    QByteArray body="ply\nformat binary_little_endian 1.0\ncomment unit m\nelement vertex "+QByteArray::number(n)+
                    "\nproperty double x\nproperty double y\nproperty double z\nproperty uchar red\nproperty uchar green\nproperty uchar blue\nend_header\n";
    for (int i=0;i<n;++i) {
        rows+=QByteArray::number(650000125+i%259)+","+QByteArray::number(-4500000250LL+i/259)+","+
              QByteArray::number(1000+i%7)+","+QByteArray::number(i%65536)+","+QByteArray::number((i*17)%65536)+","+
              QByteArray::number((i*51)%65536)+","+(i%23==2?"0,":"1,")+QByteArray::number(i%127)+","+(i%16==3?"0\n":"1\n");
        for(double v:{650000.125+.125*(i%259),-4500000.25+.25*(i/259),1.00000000004+i%7}) {
            auto bits=qToLittleEndian(std::bit_cast<quint64>(v));
            body.append(reinterpret_cast<const char*>(&bits),8);
        }
        body.append(char(i%256));body.append(char((i*17)%256));body.append(char((i*51)%256));
        if (i%4096==4095 || i==n-1) {
            CHECK(ordinary.write(body)==body.size() && text.write(rows)==rows.size());
            rows.clear(); body.clear();
        }
    }
    text.close();ordinary.close();
    CHECK(station(scan,n));
    const auto oldCSV=sha(csv),oldScan=sha(scan);
    CHECK(!oldCSV.isEmpty() && !oldScan.isEmpty());
    const auto preview=textpoints::inspect(csv);
    CHECK(preview.error.isEmpty() && preview.width==9);
    textpoints::Mapping m;
    m.col={0,1,2,3,4,5,7};
    m.color=textpoints::ColorScale::Word;
    m.colorValidityColumn=6;
    m.intensityValidityColumn=8;
    const auto stop=[](int pct){return pct<60;};
    auto cancelled=textpoints::convert(preview,m,d.path(),stop);
    CHECK(cancelled.cancelled && !cancelled.stage);
    auto cancelledScan=readE57Stations(scan,d.path(),stop);
    CHECK(cancelledScan.cancelled && !cancelledScan.stage);
    auto t=textpoints::convert(preview,m,d.path());
    auto e=readE57Stations(scan,d.path());
    CHECK(t.stage && t.metadata["sourceSha256"].toString().toLatin1()==oldCSV);
    CHECK(e.stage && e.layers.size()==1 && e.layers[0].station["pointCount"].toInteger()==n);
    CHECK(QFile::copy(t.path,d.filePath("text.ply")) && sha(t.path)==sha(d.filePath("text.ply")));
    CHECK(QFile::copy(e.layers[0].path,d.filePath("station.ply")) && sha(e.layers[0].path)==sha(d.filePath("station.ply")));
    CHECK(oldCSV==sha(csv) && oldScan==sha(scan));
    return true;
}
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    if(argc!=2) return 2;
    const QDir d(app.arguments()[1]);
    if(!d.exists() || !d.isEmpty())return 2;
    return create(d,8192) && create(d,262147) ? 0:1;
}
