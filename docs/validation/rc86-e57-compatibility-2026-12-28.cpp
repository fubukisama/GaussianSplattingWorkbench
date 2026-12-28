// Linux QtCore check. Use with the adjacent Python driver in a fresh synthetic workspace.
#include "E57Import.h"
#include <E57SimpleWriter.h>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <array>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace {
void writeFixture(const QString &path, bool rejectLast) {
    if (QFileInfo::exists(path)) throw std::runtime_error("Fixture already exists");
    e57::WriterOptions options;
    options.guid = rejectLast ? "{00000000-0000-4000-8000-000000000002}" : "{00000000-0000-4000-8000-000000000001}";
    options.coordinateMetadata = R"(LOCAL_CS["Synthetic",LOCAL_DATUM["Bench",0],UNIT["metre",1]])";
    e57::Writer writer(path.toUtf8().toStdString(), options);
    e57::Data3D a;
    a.name = "測站 A";
    a.guid = "{00000000-0000-4000-8000-000000000011}";
    a.pointCount = 6;
    auto &af = a.pointFields;
    af.cartesianXField = af.cartesianYField = af.cartesianZField = af.cartesianInvalidStateField = true;
    af.colorRedField = af.colorGreenField = af.colorBlueField = af.isColorInvalidField = true;
    af.intensityField = af.isIntensityInvalidField = true;
    af.pointRangeNodeType = af.intensityNodeType = e57::NumericalNodeType::Double;
    a.colorLimits.colorRedMaximum = a.colorLimits.colorGreenMaximum = a.colorLimits.colorBlueMaximum = 65535.;
    a.intensityLimits.intensityMaximum = 1024.;
    std::array<double,6> x{0,650000.12500001,2,-3.25,4,5}, y{0,-4500000.2500001,2,3,4,5},
                         z{0,1.00000000004,2,3,4,5}, amplitude{0,511,1000,37.125,256,0};
    std::array<int8_t,6> invalid{0,0,1,0,2,0}, noI{0,1,0,0,0,1}, noRgb{0,1,0,0,0,0};
    std::array<uint16_t,6> red{0,65535,7,1,11,65535}, green{0,444,8,32768,12,257}, blue{0,333,9,65535,13,0};
    e57::Data3DPointsDouble ac;
    ac.cartesianX=x.data(); ac.cartesianY=y.data(); ac.cartesianZ=z.data();
    ac.cartesianInvalidState=invalid.data(); ac.intensity=amplitude.data(); ac.isIntensityInvalid=noI.data();
    ac.colorRed=red.data(); ac.colorGreen=green.data(); ac.colorBlue=blue.data(); ac.isColorInvalid=noRgb.data();
    writer.WriteData3DData(a,ac);

    e57::Data3D b;
    b.name = a.name;
    b.guid = "{00000000-0000-4000-8000-000000000012}";
    b.pointCount = 4;
    b.pose.rotation.w=b.pose.rotation.z=std::sqrt(.5);
    b.pose.translation.x=100.125; b.pose.translation.y=-20.5; b.pose.translation.z=3.25;
    auto &bf=b.pointFields;
    bf.sphericalRangeField=bf.sphericalAzimuthField=bf.sphericalElevationField=bf.sphericalInvalidStateField=true;
    bf.pointRangeNodeType=bf.angleNodeType=e57::NumericalNodeType::Double;
    bf.intensityField=true;
    bf.intensityNodeType=e57::NumericalNodeType::ScaledInteger;
    bf.intensityScale=.125;
    b.intensityLimits.intensityMaximum=1024.;
    std::array<double,4> range{2,3,4,5}, az{0,std::numbers::pi/2,0,0}, el{0,0,std::numbers::pi/6,0},
                         value{100,0,25.125,900};
    std::array<int8_t,4> missing{0,0,0,1};
    e57::Data3DPointsDouble bc;
    bc.sphericalRange=range.data(); bc.sphericalAzimuth=az.data(); bc.sphericalElevation=el.data();
    bc.sphericalInvalidState=missing.data(); bc.intensity=value.data();
    writer.WriteData3DData(b,bc);

    e57::Data3D c;
    c.name="C";
    c.guid = "{00000000-0000-4000-8000-000000000013}";
    c.pointCount=2;
    c.pose.translation.z=4;
    auto &cf=c.pointFields;
    cf.cartesianXField=cf.cartesianYField=cf.cartesianZField=cf.cartesianInvalidStateField=true;
    cf.pointRangeNodeType=e57::NumericalNodeType::ScaledInteger;
    cf.pointRangeScale=.125;
    std::array<double,2> cx{1.25,-.5}, cy{2.375,-3.125}, cz{0,.125};
    std::array<int8_t,2> mask{0,0};
    if (rejectLast) mask.fill(1);
    e57::Data3DPointsDouble cc;
    cc.cartesianX=cx.data(); cc.cartesianY=cy.data(); cc.cartesianZ=cz.data();
    cc.cartesianInvalidState=mask.data();
    writer.WriteData3DData(c,cc);
    if (!writer.Close()) throw std::runtime_error("Writer failed to close");
}

// A homogeneous station straddling the native reader's 32,768-record block.
void writeBoundary(const QString &path) {
    if (QFileInfo::exists(path)) throw std::runtime_error("Fixture already exists");
    e57::WriterOptions options;
    options.guid="{00000000-0000-4000-8000-000000000003}";
    e57::Writer writer(path.toUtf8().toStdString(),options);
    e57::Data3D a;
    a.guid="{00000000-0000-4000-8000-000000000014}";
    a.name="Boundary";
    a.pointCount=32771;
    auto &f=a.pointFields;
    f.cartesianXField=f.cartesianYField=f.cartesianZField=f.cartesianInvalidStateField=true;
    f.intensityField=f.isIntensityInvalidField=true;
    f.pointRangeNodeType=e57::NumericalNodeType::ScaledInteger;
    f.pointRangeScale=.125;
    f.intensityNodeType=e57::NumericalNodeType::Integer;
    a.intensityLimits.intensityMaximum=255.;
    std::vector<double> x(a.pointCount),y(a.pointCount),z(a.pointCount,-4.25),amp(a.pointCount,0.);
    std::vector<int8_t> bad(a.pointCount,0),noI(a.pointCount,0);
    for(size_t i=0;i<a.pointCount;++i) {x[i]=(i%1024)*.125; y[i]=double(i/1024);}
    bad[32767]=1;
    amp[32767]=100;
    noI[32768]=1;
    amp[32768]=200;
    e57::Data3DPointsDouble points;
    points.cartesianX=x.data(); points.cartesianY=y.data(); points.cartesianZ=z.data();
    points.cartesianInvalidState=bad.data(); points.intensity=amp.data(); points.isIntensityInvalid=noI.data();
    writer.WriteData3DData(a,points);
    if (!writer.Close()) throw std::runtime_error("Writer failed to close");
}
} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc,argv);
    const auto args=app.arguments();
    if (args.size()==3 && args.at(1)=="fixtures") {
        QDir d(args.at(2));
        if (!d.exists() || !d.isEmpty()) return 2;
        try {
            writeFixture(d.filePath("站点 3.e57"),false);
            writeFixture(d.filePath("no-valid-last.e57"),true);
            writeBoundary(d.filePath("boundary.e57"));
        } catch (const std::exception &error) {
            std::fprintf(stderr,"Writer failed: %s\n",error.what());
            return 3;
        }
        return 0;
    }
    if (args.size()!=4 || !QDir(args.at(2)).isEmpty()) return 2;
    const int stop=args.at(3).toInt();
    QJsonArray ticks,layers;
    auto r=gsw::readE57Stations(args.at(1),args.at(2),[&](int pc){ticks.append(pc);return pc<stop;});
    for(const auto &layer:r.layers)
        layers.append(QJsonObject{{"file",QFileInfo(layer.path).fileName()},{"meta",layer.station}});
    if (r.stage) r.stage->setAutoRemove(false); // Python owns this fresh temporary workspace.
    const QJsonObject report{{"ticks",ticks},{"staged",bool(r.stage)},{"error",r.error},
                             {"cancelled",r.cancelled},{"layers",layers},{"qt",qVersion()}};
    std::puts(QJsonDocument(report).toJson(QJsonDocument::Compact).constData());
}
