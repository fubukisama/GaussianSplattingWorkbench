// SPDX-License-Identifier: MIT
// RC55. Run without arguments. Creates only private, temporary synthetic files.
#include "PlyPointCloudLoader.h"
#include "TextPointImport.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <cmath>
#include <cstdio>

using namespace gsw;
using namespace gsw::textpoints;

static QByteArray bytes(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray{};
}
static QString sha(const QByteArray &data) {
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc != 1) return 2;
    struct Case { QString name; QByteArray header; QString unit; bool intensity, word; };
    const Case inputs[] = {
        {"millimetres.csv", "x[mm],y[mm],z[mm],red,green,blue,intensity\n", "mm", true, false},
        {"mixed.csv", "x[mm],y[cm],z[mm],red,green,blue,intensity\n", "", true, false},
        {"centimetres.csv", "x(cm),y(cm),z(cm),red,green,blue,intensity\n", "cm", true, true},
        {"mapped.xyz", "", "", true, false},
        {"standard.xyz", "", "", false, false}
    };
    const double xyz[3][3] = {{1.25,2,-.5},{2.5,3,4},{3.75,-1,8}};
    const int rgb[3][3] = {{0,128,255},{250,10,8},{8,64,127}};
    const int code[] = {1,0,255};
    QJsonArray cases;
    for (const auto &c : inputs) {
        QTemporaryDir tmp;
        if (!tmp.isValid()) return 3;
        const auto input = tmp.filePath(c.name);
        QByteArray rows = c.word
            ? "1.25,2,-0.5,0,32768,65535,0\n2.5,3,4,64250,2570,2056,NA\n3.75,-1,8,2056,16448,32639,12.5\n"
            : "1.25,2,-0.5,0,128,255,0\n2.5,3,4,250,10,8,NA\n3.75,-1,8,8,64,127,12.5\n";
        if (!c.intensity) rows = "1.25,2,-0.5,0,128,255\n2.5,3,4,250,10,8\n3.75,-1,8,8,64,127\n";
        if (c.header.isEmpty()) rows.replace(',', ' ');
        const QByteArray original = c.header + rows;
        QFile f(input);
        if (!f.open(QIODevice::NewOnly | QIODevice::WriteOnly) || f.write(original) != original.size()) return 4;
        f.close();

        const auto preview = inspect(input);
        auto map = preview.suggested;
        if (c.word) map.color = ColorScale::Word; // explicit choice for 16-bit RGB
        if (!preview.error.isEmpty() || !mappingError(preview,map).isEmpty()) return 5;
        const auto out = convert(preview,map,tmp.path());
        if (!out.stage || out.cancelled || !out.error.isEmpty()) return 6;
        const auto m = out.metadata;
        if (m["sourceSha256"] != sha(original) || m["name"] != c.name ||
            m["columnsZeroBased"].toArray() != QJsonArray{0,1,2,3,4,5,c.intensity ? 6 : -1} ||
            m["pointCount"] != 3 || m["validColorCount"] != 3 || m["hasIntensity"] != c.intensity ||
            m["validIntensityCount"] != (c.intensity ? 2 : 0) || m["rgbMaximum"] != (c.word ? 65535 : 255) ||
            (c.intensity ? m["intensityRange"].toArray() != QJsonArray{0,12.5} : m.contains("intensityRange"))) return 7;
        const auto ply = bytes(out.path);
        const auto cloud = PlyPointCloudLoader::load(out.path);
        const auto &coord = cloud.coordinates;
        if (ply.isEmpty() || !cloud.isValid() || cloud.hasGaussianAttributes || cloud.hasSurfelAttributes ||
            cloud.previewOnly || cloud.vertices.size()!=3 || cloud.sourceVertexCount!=3 || !coord.sourceUsesFloat64 ||
            coord.unitDeclared != !c.unit.isEmpty() ||
            (coord.unitDeclared ? sceneLengthUnitSymbol(coord.unit)!=c.unit : coord.unit!=SceneLengthUnit::Unknown)) return 8;
        QStringList fields{"x","y","z","red","green","blue","text_red","text_green","text_blue","text_color_valid"};
        if (c.intensity) fields << "intensity" << "intensity_valid" << "gsw_point_intensity_code";
        PlyGeometryVisitor visitor;
        visitor.includeSourceScalars = true;
        visitor.begin = [&](const PlySourceGeometry &g) {
            return g.vertexCount==3 && !g.faceCount && g.colors && !g.gaussian && g.scalarNames==fields;
        };
        QJsonArray codes;
        int seen = 0;
        visitor.vertex = [&](qint64 i, const PlySourceVertex &s) {
            if (i!=seen || i>=3 || !s.sourceScalars || s.sourceScalars->size()!=fields.size()) return false;
            const auto &raw = *s.sourceScalars;
            const auto &v = cloud.vertices[i];
            const auto p = coord.globalFromLocal({v.x,v.y,v.z});
            if (v.sourceIndex!=i || raw[9]!=1) return false;
            const double displayed[] = {p.x,p.y,p.z}, source[] = {s.position.x,s.position.y,s.position.z};
            const float channels[] = {v.red,v.green,v.blue};
            for (int j=0;j<3;++j) {
                const auto color = rgb[i][j];
                const auto originalColor = !c.word ? color : (i==0 && j==1 ? 32768 : color*257);
                if (displayed[j]!=xyz[i][j] || source[j]!=xyz[i][j] || raw[j]!=xyz[i][j] ||
                    raw[j+3]!=color || raw[j+6]!=originalColor || channels[j]!=color/255.f ||
                    s.color[j]!=color/255.f) return false;
            }
            // For ordinary points the loader packs the normalized display code in rotationX.
            if (v.rotationX != (c.intensity ? code[i]/255.f : 0.f)) return false;
            if (c.intensity) {
                if ((i==1 ? !std::isnan(raw[10]) : raw[10]!=(i==0 ? 0. : 12.5)) ||
                    raw[11]!=(i!=1) || raw[12]!=code[i]) return false;
                codes.append(raw[12]);
            }
            ++seen;
            return true;
        };
        QString error;
        if (!PlyPointCloudLoader::visitSourceGeometry(out.path,visitor,error) || seen!=3) {
            std::fprintf(stderr,"%s, row %d: %s\n",qPrintable(c.name),seen,qPrintable(error));
            return 9;
        }
        if (bytes(input)!=original || bytes(out.path)!=ply) return 10;
        cases.append(QJsonObject{{"name",c.name},{"sourceSha256",sha(original)},{"plySha256",sha(ply)},
            {"unit",coord.unitDeclared ? sceneLengthUnitSymbol(coord.unit) : QString("unknown")},
            {"rows",seen},{"sourceRgbMaximum",m["rgbMaximum"]},{"intensityPresent",c.intensity},
            {"validIntensityCount",m["validIntensityCount"]},{"intensityCodes",codes}});
    }
    const QJsonObject report{{"qt",qVersion()},{"passed",cases.size()},{"cases",cases}};
    std::fputs(QJsonDocument(report).toJson().constData(),stdout);
}
