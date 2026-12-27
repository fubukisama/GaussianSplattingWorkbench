// See the adjacent report. Link the production reader and Qt6Core only.
#include "PtxImport.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QtEndian>
#include <array>
#include <bit>
#include <cstdio>
#include <map>
#include <stdexcept>
#include <vector>

namespace {
using Vec = std::array<double,3>;
using Rgb = std::array<int,3>;

struct Point {
    int cell;
    Vec local, world;
    double intensity;
    int displayCode;
    Rgb rgb{};
};
struct Station {
    QByteArray block;
    int columns, rows, fields;
    QJsonArray position, axes, matrix, range;
    std::vector<Point> points;
};

// Fixed controls in metres. Registered pose and point matrix are separate.
// World coordinates and display codes are hand calculated, not reader outputs.
const Station a{
    "3\n2\n10 -2 0.5\n0 1 0\n-1 0 0\n0 0 1\n"
    "0 1 0 0\n-1 0 0 0\n0 0 1 0\n10 -2 0.5 1\n"
    "0 0 0 0 0 0 0\n2 10 -0.5 0 0 17 255\n1.25 -0.5 3 0.25 0 0 0\n"
    "0 0 0 0 0 0 0\n-2 3 0.5 0.5 255 0 4\n0 -1 0.25 1 8 91 21\n",
    3,2,7, {10,-2,0.5},
    {QJsonArray{0,1,0},QJsonArray{-1,0,0},QJsonArray{0,0,1}},
    {QJsonArray{0,1,0,0},QJsonArray{-1,0,0,0},QJsonArray{0,0,1,0},QJsonArray{10,-2,0.5,1}},
    {0,1}, {
        {1,{2,10,-0.5},{0,0,0},0,1,{0,17,255}},
        {2,{1.25,-0.5,3},{10.5,-0.75,3.5},0.25,65,{0,0,0}},
        {4,{-2,3,0.5},{7,-4,1},0.5,128,{255,0,4}},
        {5,{0,-1,0.25},{11,-2,0.75},1,255,{8,91,21}}
    }
};
const Station b{
    "2\n2\n-4 1 2\n1 0 0\n0 0 1\n0 -1 0\n"
    "1 0 0 0\n0 0 1 0\n0 -1 0 0\n-4 1 2 1\n"
    "1 2 3 0.25\n0 0 0 0\n0 -3 0.5 0.5\n0.5 0 -2 0.75\n",
    2,2,4, {-4,1,2},
    {QJsonArray{1,0,0},QJsonArray{0,0,1},QJsonArray{0,-1,0}},
    {QJsonArray{1,0,0,0},QJsonArray{0,0,1,0},QJsonArray{0,-1,0,0},QJsonArray{-4,1,2,1}},
    {0.25,0.75}, {
        {0,{1,2,3},{-3,-2,4},0.25,1},
        {2,{0,-3,0.5},{-4,0.5,-1},0.5,128},
        {3,{0.5,0,-2},{-3.5,3,2},0.75,255}
    }
};
const Station c{
    "1\n2\n-8 1 0\n0 -1 0\n1 0 0\n0 0 1\n"
    "1 0 0 0\n0 1 0 0\n0 0 1 0\n0 0 0 1\n"
    "4 5 6 0.5 0 0 0\n-1 2 0 0.5 0 0 0\n",
    1,2,7, {-8,1,0},
    {QJsonArray{0,-1,0},QJsonArray{1,0,0},QJsonArray{0,0,1}},
    {QJsonArray{1,0,0,0},QJsonArray{0,1,0,0},QJsonArray{0,0,1,0},QJsonArray{0,0,0,1}},
    {0.5,0.5}, {
        {0,{4,5,6},{4,5,6},0.5,128},
        {1,{-1,2,0},{-1,2,0},0.5,128}
    }
};

void check(bool ok,const char *what) {
    if (!ok) throw std::runtime_error(what);
}
QString hash(const QByteArray &bytes) {
    return QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
}
QByteArray readFile(const QString &path) {
    QFile f(path);
    check(f.open(QIODevice::ReadOnly),"open");
    const auto data=f.readAll();
    check(f.error()==QFile::NoError,"read");
    return data;
}

QByteArray verify(const gsw::ptx::Layer &layer,const Station &s,int index,
                  const QFileInfo &file,const QString &sha) {
    const auto &m=layer.metadata;
    const int count=int(s.points.size()), cells=s.rows*s.columns;
    int colored=0;
    for (const auto &p:s.points) colored+=(p.rgb!=Rgb{});
    const auto source=m["ptxSource"].toObject();
    check(m["schema"]=="gsw.text_points/1" && m["pointCount"]==count &&
          m["validColorCount"]==colored && m["hasRgb"]==(colored>0) &&
          m["validIntensityCount"]==count && m["hasIntensity"]==true &&
          m["intensityRange"]==s.range,"station attributes");
    check(source["schema"]=="gsw.ptx_source/1" && source["format"]=="Cyclone ASCII" &&
          source["sourceUnit"]=="m" && source["index"]==index &&
          source["sourceFile"]==file.fileName() && source["sourceSha256"]==sha &&
          m["sourceSha256"]==sha && source["sourceKey"]==hash(file.canonicalFilePath().toUtf8()),
          "source identity");
    check(source["columns"]==s.columns && source["rows"]==s.rows && source["fields"]==s.fields &&
          source["cellOrder"]=="file" && source["sourceCellCount"]==cells &&
          source["sourcePointCount"]==count && source["missingCells"]==cells-count,"grid");
    check(source["scannerPosition"]==s.position && source["scannerAxes"]==s.axes &&
          source["pointMatrixRows"]==s.matrix,"pose and point matrix");

    const auto ply=readFile(layer.path);
    const QByteArray prefix="ply\nformat binary_little_endian 1.0\ncomment unit m\ncomment gsw_ptx_source ";
    const auto newline=ply.indexOf('\n',prefix.size());
    check(ply.startsWith(prefix) && newline>prefix.size(),"PLY prefix");
    const auto encoded=ply.mid(prefix.size(),newline-prefix.size());
    check(QJsonDocument::fromJson(QByteArray::fromBase64(encoded)).object()==source,"PLY provenance");
    QByteArray layout="element vertex "+QByteArray::number(count)+"\n"
                      "property double x\nproperty double y\nproperty double z\n";
    if (s.fields==7) layout+="property uchar red\nproperty uchar green\nproperty uchar blue\n"
                            "property double text_red\nproperty double text_green\n"
                            "property double text_blue\nproperty uchar text_color_valid\n";
    layout+="property double intensity\nproperty uchar intensity_valid\nproperty uchar gsw_point_intensity_code\n"
            "property double ptx_local_x\nproperty double ptx_local_y\nproperty double ptx_local_z\n"
            "property uint ptx_cell\nend_header\n";
    check(ply.mid(newline+1,layout.size())==layout,"PLY schema");
    const auto payload=ply.mid(newline+1+layout.size());
    const int stride=s.fields==7 ? 90 : 62;
    check(payload.size()==count*stride,"PLY size");
    for (int i=0;i<count;++i) {
        const auto &p=s.points.at(i);
        const auto *r=payload.constData()+i*stride;
        const auto real=[r](int offset){ return std::bit_cast<double>(qFromLittleEndian<quint64>(r+offset)); };
        const int intensity=s.fields==7 ? 52 : 24;
        check(qFromLittleEndian<quint32>(r+stride-4)==quint32(p.cell),"cell ordinal");
        for (int j=0;j<3;++j) {
            check(real(8*j)==p.world[j] && real(intensity+10+8*j)==p.local[j],"world/local");
            if (s.fields==7) {
                const bool valid=p.rgb!=Rgb{};
                check(real(27+8*j)==p.rgb[j] && quint8(r[51])==valid &&
                      quint8(r[24+j])==(valid ? p.rgb[j] : 160),"source/display RGB");
            }
        }
        check(real(intensity)==p.intensity && r[intensity+8]==1 &&
              quint8(r[intensity+9])==p.displayCode,"intensity");
    }
    return payload;
}

QJsonObject exercise() {
    QTemporaryDir work;
    check(work.isValid(),"workspace");
    const std::map<char,const Station *> fixtures{{'A',&a},{'B',&b},{'C',&c}};
    std::map<char,QByteArray> controls;
    QJsonObject sources, payloads;
    int layers=0, compared=0, vertices=0, missing=0;
    for (const QByteArray &order:QList<QByteArray>{"A","B","C","ABC","BCA","CAB"}) {
        QByteArray input;
        for (char id:order) input+=fixtures.at(id)->block;
        const auto path=work.filePath(QString::fromLatin1(order)+".ptx");
        QFile f(path);
        check(f.open(QIODevice::WriteOnly|QIODevice::NewOnly) && f.write(input)==input.size() && f.flush(),"fixture");
        f.close();
        const auto sha=hash(input);
        const auto result=gsw::ptx::readCyclone(path,work.path());
        check(result.stage && result.error.isEmpty() && !result.cancelled &&
              result.layers.size()==order.size(),"reader result");
        check(readFile(path)==input,"source unchanged");
        sources.insert(QString::fromLatin1(order),sha);
        for (int i=0;i<order.size();++i) {
            const char id=order.at(i);
            const auto &s=*fixtures.at(id);
            const auto data=verify(result.layers.at(i),s,i+1,QFileInfo(path),sha);
            if (order.size()==1) {
                controls.emplace(id,data);
                payloads.insert(QString(QChar::fromLatin1(id)),hash(data));
            } else {
                check(data==controls.at(id),"changed payload in multi-station file");
                ++compared;
            }
            ++layers;
            vertices+=int(s.points.size());
            missing+=s.columns*s.rows-int(s.points.size());
        }
    }
    return {{"source_sha256",sources},{"single_station_vertex_sha256",payloads},
            {"layers",layers},{"valid_points",vertices},{"missing_cells",missing},
            {"multi_station_payload_matches",compared}};
}
} // namespace

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        const auto json=QJsonDocument(exercise()).toJson(QJsonDocument::Indented);
        return std::fwrite(json.constData(),1,size_t(json.size()),stdout)==size_t(json.size()) ? 0 : 1;
    } catch (const std::exception &e) {
        std::fprintf(stderr,"PTX station check failed: %s\n",e.what());
        return 1;
    }
}
