// QtCore only. Build against TextPointImport.cpp at either revision.
// Names and byte streams are synthetic. No project, third-party point data or UI.
#include "TextPointImport.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

using namespace gsw::textpoints;
using Columns = std::array<int, 7>;
constexpr double absent = std::numeric_limits<double>::quiet_NaN();
struct Point {
    std::array<double, 3> xyz, rgb{};
    std::array<int, 3> display{};
    double intensity = absent;
    int code = 0;
};
struct Sample {
    QString name;
    QByteArray bytes;
    QString separator;
    int header, first;
    Columns columns;
    QByteArray unit;
    std::vector<Point> points;
    bool standard = false;
    ColorScale scale = ColorScale::Byte;
    Options options{};
    bool manual = false;
};

static QByteArray sha(const QByteArray &data) {
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
}
static bool matches(const QByteArray &data, const Sample &s) {
    const bool rgb = s.columns[3] >= 0, intensity = s.columns[6] >= 0;
    QByteArray header = "ply\nformat binary_little_endian 1.0\n";
    if (!s.unit.isEmpty()) header += "comment unit " + s.unit + '\n';
    header += "element vertex " + QByteArray::number(int(s.points.size())) + '\n';
    header += "property double x\nproperty double y\nproperty double z\n";
    if (rgb) header += "property uchar red\nproperty uchar green\nproperty uchar blue\n"
        "property double text_red\nproperty double text_green\nproperty double text_blue\n"
        "property uchar text_color_valid\n";
    if (intensity) header += "property double intensity\nproperty uchar intensity_valid\n"
        "property uchar gsw_point_intensity_code\n";
    header += "end_header\n";
    const int stride = 24 + (rgb ? 28 : 0) + (intensity ? 10 : 0);
    if (!data.startsWith(header) || data.size() != header.size() + stride * qsizetype(s.points.size()))
        return false;
    const char *cur = data.constData() + header.size();
    auto byte = [&] { return quint8(*cur++); };
    auto real = [&](double expected) {
        const double v = std::bit_cast<double>(qFromLittleEndian<quint64>(cur));
        cur += 8;
        return std::isnan(expected) ? std::isnan(v) : v == expected;
    };
    for (const auto &pt : s.points) {
        for (double x : pt.xyz) if (!real(x)) return false;
        if (rgb) {
            for (int c : pt.display) if (byte() != c) return false;
            bool valid = true;
            for (double c : pt.rgb) {
                if (!real(c)) return false;
                valid &= std::isfinite(c);
            }
            if (byte() != int(valid)) return false;
        }
        if (intensity && (!real(pt.intensity) || byte() != int(std::isfinite(pt.intensity))
                          || byte() != pt.code)) return false;
    }
    return cur == data.constData() + data.size();
}

static QJsonObject check(const Sample &s) {
    QTemporaryDir root;
    if (!root.isValid()) return {{"error", "temporary directory"}};
    QFile file(root.filePath(s.name));
    if (!file.open(QIODevice::WriteOnly) || file.write(s.bytes) != s.bytes.size() || !file.flush())
        return {{"error", "fixture"}};
    file.close();
    const auto original = QString::fromLatin1(sha(s.bytes));
    const auto p = inspect(file.fileName(), s.options);
    Mapping m = p.suggested;
    if (s.manual) m.col = s.columns;
    if (s.scale == ColorScale::Word) m.color = s.scale;
    const auto error = mappingError(p, m);
    const auto result = convert(p, m, root.path());
    const bool intact = file.open(QIODevice::ReadOnly) && file.readAll() == s.bytes;
    QJsonArray cols;
    for (int c : s.columns) cols.append(c);
    const int n = int(s.points.size());
    const bool rgb = s.columns[3] >= 0, intensity = s.columns[6] >= 0;
    int ni = 0, nc = 0;
    double lo = 0, hi = 0;
    for (const auto &pt : s.points) {
        if (std::isfinite(pt.intensity)) {
            lo = ni ? std::min(lo, pt.intensity) : pt.intensity;
            hi = ni ? std::max(hi, pt.intensity) : pt.intensity;
            ++ni;
        }
        if (rgb && std::all_of(pt.rgb.begin(), pt.rgb.end(), [](double x){ return std::isfinite(x); })) ++nc;
    }
    const double maximum = s.scale == ColorScale::Word ? 65535. : s.scale == ColorScale::Unit ? 1. : 255.;
    QJsonObject expected{{"schema","gsw.text_points/1"}, {"name",s.name}, {"pointCount",n},
        {"hasRgb",rgb}, {"hasIntensity",intensity}, {"validIntensityCount",ni}, {"validColorCount",nc},
        {"delimiter",s.separator}, {"columnsZeroBased",cols}, {"headerLine",s.header},
        {"skippedLines",s.options.skip}, {"rgbMaximum",maximum}, {"sourceSha256",original}};
    if (ni) expected.insert("intensityRange", QJsonArray{lo,hi});
    bool preview = p.error.isEmpty() && error.isEmpty() && p.headerLine == s.header
        && p.standard == s.standard && p.rows.size() == std::min(n,20)
        && p.lineNumbers.size() == p.rows.size() && m.col == s.columns && m.color == s.scale;
    for (int i = 0; preview && i < p.rows.size(); ++i)
        preview = p.lineNumbers[i] == s.first + i;
    const bool meta = result.metadata == expected;
    QByteArray ply;
    if (result.stage) {
        QFile out(result.path);
        if (out.open(QIODevice::ReadOnly)) ply = out.readAll();
    }
    const bool binary = matches(ply, s);
    const bool pass = preview && intact && result.error.isEmpty() && !result.cancelled && meta && binary;
    QJsonObject row{{"name",s.name}, {"firstMode",s.options.header == Header::First},
        {"sourceSha256",original}, {"sourceUnchanged",intact}, {"headerLine",p.headerLine},
        {"standard",p.standard}, {"preview",preview}, {"metadata",meta}, {"ply",binary}, {"pass",pass}};
    if (!error.isEmpty()) row.insert("mappingError",error);
    if (!result.error.isEmpty()) row.insert("convertError",result.error);
    if (!ply.isEmpty()) row.insert("plySha256",QString::fromLatin1(sha(ply)));
    return row;
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const Columns xyz{0,1,2,-1,-1,-1,-1}, xyzi{0,1,2,-1,-1,-1,3}, rgb{0,1,2,3,4,5,-1};
    const Point color{{1,2,3},{0,128,255},{0,128,255}};
    const QByteArray csv = "x,y,z,red,green,blue\n1,2,3,0,128,255\n";
    std::vector<Sample> cases;
    auto compare = [&](Sample s) {
        cases.push_back(s);
        s.options.header = Header::First;
        cases.push_back(s);
    };
    compare({"canonical.csv", "# X,Y,Z,R,G,B\n" + csv, "comma",2,3,rgb,{}, {color},true});
    compare({"axes.csv", "// X[cm],Y[cm],Z[cm],id\nZ[mm],X[mm],Y[mm],id\n3000,1000,2000,42\n",
        "comma",2,3,{1,2,0,-1,-1,-1,-1},"mm", {{{1000,2000,3000}}}});
    compare({"強度.xyz", "\xEF\xBB\xBF# X\tY\tZ\tR\tG\tB\tI\r\n"
        "B\tY[cm]\t強度\tR\tZ[cm]\tG\tX[cm]\r\n"
        "65535\t2.25\t0\t0\t-4\t32768\t1e3\r\n\t9\tNA\t100\t11\t200\t8\r\n",
        "tab",2,3,{6,1,4,3,5,0,2},"cm",
        {{{1000,2.25,-4},{0,32768,65535},{0,128,255},0,128},
         {{8,9,11},{100,200,absent},{160,160,160}}},false,ColorScale::Word});
    compare({"space.xyz", "# X[mm] Y[mm] Z[mm] I\nX(m) Y(m) Z(m) I\n"
        "1  2 -3 -2\n4  5 6 0\n7 8 9 2\n","space",2,3,xyzi,"m",
        {{{1,2,-3},{},{},-2,1},{{4,5,6},{},{},0,128},{{7,8,9},{},{},2,255}}});
    compare({"颜色.csv", "// X;Y;Z;R;G;B;I;id\nid;Z;RF;GF;BF;X;Y;强度\n"
        "\"A; \"\"B\"\"\";-.5;.5;1;0;650000.125;4500000.25;0\n",
        "semicolon",2,3,{5,6,1,2,3,4,7},{},
        {{{650000.125,4500000.25,-.5},{.5,1,0},{128,255,0},0,128}},false,ColorScale::Unit});
    cases.push_back({"plain.csv",csv,"comma",1,2,rgb,{}, {color},true});
    cases.push_back({"plain.xyz","1 2 3   0 128 255\n","space",0,1,rgb,{}, {color},true});
    cases.push_back({"labels.csv","# X,Y,Z,note1,note2,note3\n1,2,3,X,Y,Z\n4,5,6,A,B,C\n",
        "comma",0,2,xyz,{}, {{{1,2,3}},{{4,5,6}}}});
    // Lowercase 'b' also names a blue channel. Explicitly leave all three
    // note fields unassigned when the user intends to read only coordinates.
    cases.push_back({"manual-notes.csv","# X,Y,Z,a,b,c\n1,2,3,X,Y,Z\n4,5,6,A,B,C\n",
        "comma",0,2,xyz,{}, {{{1,2,3}},{{4,5,6}}},false,ColorScale::Byte,{},true});
    cases.push_back({"comment.xyz","# X[mm]\tY[mm]\tZ[mm]\tI\n1\t2\t3\t\n4\t5\t6\t0\n",
        "tab",0,2,xyzi,{}, {{{1,2,3}},{{4,5,6},{},{},0,128}}});
    cases.push_back({"mixed.csv","X[m],Y[cm],Z[m]\n1,2,3\n","comma",1,2,xyz,{}, {{{1,2,3}}}});
    cases.push_back({"manual.xyz","-4 30  10 20\n","space",0,1,{2,3,1,-1,-1,-1,0},{},
        {{{10,20,30},{},{},-4,128}},false,ColorScale::Byte,{Delimiter::Space,Header::None,0},true});
    cases.push_back({"skipped.csv","Survey\n# X,Y,Z\n\nX[mm],Y[mm],Z[mm]\n1,2,3\n","comma",4,5,
        xyz,"mm", {{{1,2,3}}},false,ColorScale::Byte,{Delimiter::Comma,Header::First,1}});
    Sample longer{"preview.csv","X,Y,Z,I\n","comma",1,2,xyzi,{},{}};
    for (int i=0; i<21; ++i) {
        longer.bytes += QByteArray::number(i) + ",2,3," + (i == 20 ? "4\n" : "0\n");
        longer.points.push_back({{double(i),2,3},{},{},i == 20 ? 4. : 0.,i == 20 ? 255 : 1});
    }
    cases.push_back(longer);
    int passed = 0;
    QJsonArray rows;
    for (const auto &s : cases) {
        const auto row = check(s);
        passed += row.value("pass").toBool();
        rows.append(row);
    }
    QJsonObject report{{"qt",qVersion()},{"passed",passed},{"total",rows.size()},{"samples",rows}};
    std::puts(QJsonDocument(report).toJson(QJsonDocument::Compact).constData());
    return passed == rows.size() ? 0 : 1;
}
