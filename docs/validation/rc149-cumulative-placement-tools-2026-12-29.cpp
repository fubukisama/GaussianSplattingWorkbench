// Synthetic cancellation window only. Use a fresh directory in the QA runner.
#include <E57SimpleWriter.h>
#include <QCoreApplication>
#include <QDir>
#include <cstdint>
#include <vector>

int main(int argc, char **argv) {
  QCoreApplication app(argc,argv);
  if (argc!=2 || !QDir().mkdir(app.arguments()[1])) return 2;
  const auto path=QDir(app.arguments()[1]).absoluteFilePath("grid.e57");
  constexpr int n=8192;
  std::vector<double> x(n),y(n),z(n,1.);
  std::vector<int32_t> row(n),col(n);
  for(int i=0;i<n;++i) {
    col[i]=i%128;
    row[i]=i/128;
    x[i]=col[i];
    y[i]=row[i];
  }
  e57::WriterOptions options;
  options.guid="{A12533DD-A512-4D37-8F9C-127FEF50D149}";
  e57::Writer writer(path.toUtf8().toStdString(),options);
  e57::Data3D layer;
  layer.name="Grid";
  layer.guid="{AAD17DD1-281A-437A-86C4-1240E2EE6149}";
  layer.pointCount=n;
  auto &f=layer.pointFields;
  f.pointRangeNodeType=e57::NumericalNodeType::Double;
  f.cartesianXField=f.cartesianYField=f.cartesianZField=true;
  f.rowIndexField=f.columnIndexField=true;
  f.rowIndexMaximum=layer.indexBounds.rowMaximum=63;
  f.columnIndexMaximum=layer.indexBounds.columnMaximum=127;
  e57::Data3DPointsDouble data;
  data.cartesianX=x.data();
  data.cartesianY=y.data();
  data.cartesianZ=z.data();
  data.rowIndex=row.data();
  data.columnIndex=col.data();
  writer.WriteData3DData(layer,data);
  writer.Close();
  return 0;
}
