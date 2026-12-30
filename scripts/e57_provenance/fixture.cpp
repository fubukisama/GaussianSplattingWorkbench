// Small public, synthetic fixture generator for verify.py only.
#include "E57Import.h"
#include <E57SimpleWriter.h>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <array>
#include <cstdio>

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  if (argc != 3) return 2;
  const QDir dest(app.arguments()[2]);
  if (!QDir().mkdir(dest.absolutePath())) return 2;
  auto source = app.arguments()[1];
  try {
    const bool alternate = source == "alternate";
    if (source == "synthetic" || alternate) {
      source = dest.filePath("合成 テスト.e57");
      e57::WriterOptions options;
      options.guid = "{A12533DD-A512-4D37-8F9C-127FEF50D120}";
      e57::Writer writer(source.toUtf8().toStdString(), options);
      // Duplicate names and XYZ, unordered sparse cells, two invalid states.
      for (int scan = 0; scan < 4; ++scan) {
        e57::Data3D layer;
        layer.name = "Station";
        layer.guid = "{AAD17DD1-281A-437A-86C4-1240E2EE627" + std::to_string(scan) + "}";
        layer.pointCount = 6;
        auto &f = layer.pointFields;
        f.pointRangeNodeType = e57::NumericalNodeType::Double;
        std::array<double, 6> x{1,2,3,4,5,6}, y{}, z{1,1,1,1,1,1};
        std::array<int32_t, 6> row{0,0,0,1,1,1}, col{0,1,2,0,1,2};
        std::array<int8_t, 6> flags{0,2,0,0,1,0}, ret{0,1,2,0,1,2}, total{3,3,3,3,3,3};
        e57::Data3DPointsDouble p;
        if (scan == 2) {
          layer.pose.translation.y = 2;
          f.sphericalRangeField = f.sphericalAzimuthField = f.sphericalElevationField = true;
          f.sphericalInvalidStateField = true;
          f.angleNodeType = e57::NumericalNodeType::Double;
          p.sphericalRange = x.data();
          p.sphericalAzimuth = y.data();
          p.sphericalElevation = y.data();
          p.sphericalInvalidState = flags.data();
          flags = {0,0,2,0,0,0};
        } else {
          f.cartesianXField = f.cartesianYField = f.cartesianZField = true;
          p.cartesianX = x.data();
          p.cartesianY = y.data();
          p.cartesianZ = z.data();
          if (scan == 0) {
            f.cartesianInvalidStateField = true;
            p.cartesianInvalidState = flags.data();
          }
          if (scan == 1) {
            row = {7,0,4,5,1,8};
            if (alternate) std::swap(row[0], row[4]);
            col = {0,3,4,2,0,4};
          }
          if (scan == 3) {
            x = {2,2,3,4,5,6};
            col = {0,0,0,1,1,1};
            f.returnIndexField = f.returnCountField = true;
            f.returnMaximum = 3;
            layer.indexBounds.returnMaximum = 2;
            p.returnIndex = ret.data();
            p.returnCount = total.data();
          }
          f.rowIndexField = f.columnIndexField = true;
          f.rowIndexMaximum = layer.indexBounds.rowMaximum = scan == 1 ? 8 : 1;
          f.columnIndexMaximum = layer.indexBounds.columnMaximum = scan == 1 ? 4 : (scan == 3 ? 1 : 2);
          p.rowIndex = row.data();
          p.columnIndex = col.data();
        }
        writer.WriteData3DData(layer, p);
      }
      writer.Close();
    }
    const auto result = gsw::readE57Stations(source, dest.path());
    if (!result.stage || !result.error.isEmpty() || result.layers.isEmpty()) return 2;
    for (const auto &layer : result.layers) {
      const auto path = dest.filePath(QString("%1.ply").arg(layer.station["index"].toInt()));
      if (!QFile::copy(layer.path, path)) return 2;
    }
    return 0;
  } catch (...) {
    std::fputs("fixture_error\n", stderr);
    return 2;
  }
}
