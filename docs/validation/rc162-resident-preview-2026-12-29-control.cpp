// Linux CPU control for the two resident preview loaders, never a renderer.
#include "PlyPointCloudLoader.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDataStream>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include <ctime>
#include <limits>

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  if (argc != 2 || (QByteArray(argv[1]) != "rc160" && QByteArray(argv[1]) != "rc162")) return 2;
  const bool baseline = QByteArray(argv[1]) == "rc160";
  constexpr int n = 65536;
  QByteArray bytes = "ply\nformat binary_little_endian 1.0\nelement vertex 65536\n"
      "property float x\nproperty float y\nproperty float z\n"
      "property uchar red\nproperty uchar green\nproperty uchar blue\n"
      "property uchar gsw_point_intensity_code\nend_header\n";
  QDataStream out(&bytes, QIODevice::Append);
  out.setFloatingPointPrecision(QDataStream::SinglePrecision);
  out.setByteOrder(QDataStream::LittleEndian);
  for (int i = 0; i < n; ++i)
    out << ((i & 1) ? float(i % 37 - 17) : std::numeric_limits<float>::quiet_NaN())
        << float(i % 23) << -0.5f << quint8(i) << quint8(i >> 8) << quint8(17) << quint8(128);
  QTemporaryDir temp;
  if (!temp.isValid() || out.status() != QDataStream::Ok) return 3;
  QFile file(temp.filePath(QStringLiteral("grid.ply")));
  if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly) || file.write(bytes) != bytes.size()) return 4;
  file.close();
  const auto hash = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
  for (int cap : {0, 21845, 32767, 32768}) {
    QElapsedTimer timer;
    const auto cpuStart = std::clock();
    timer.start();
    const auto data = cap ? gsw::PlyPointCloudLoader::load(file.fileName(), cap)
                          : gsw::PlyPointCloudLoader::load(file.fileName());
    const auto ns = timer.nsecsElapsed();
    const auto cpuEnd = std::clock();
    if (cpuStart < 0 || cpuEnd <= cpuStart) return 12;
    const auto cpuUs = static_cast<long long>(1e6*(cpuEnd-cpuStart)/CLOCKS_PER_SEC);
    const bool miss = cap == 32768;
    if (data.sourceVertexCount != n || data.sourcePositions.size() != n) return 5;
    const bool oldFailure = baseline && miss;
    if (oldFailure) {
      if (data.isValid() || !data.vertices.isEmpty() ||
          data.error != QStringLiteral("The PLY file contains no finite vertices.")) return 6;
    } else {
      if (!data.isValid()) return 7;
      int seen = 0;
      for (int j = 0; j < (cap ? cap : n); ++j) {
        const int i = miss ? 2*j+1 : cap ? int(qint64(j)*n/cap) : j;
        if (!(i & 1)) continue;
        if (seen >= data.vertices.size()) return 8;
        const auto &v = data.vertices.at(seen++);
        if (v.sourceIndex != quint32(i) || v.x != i % 37 - 17 || v.y != i % 23 ||
            v.z != -.5f || v.red != (i & 255)/255.f || v.green != (i >> 8)/255.f ||
            v.blue != 17/255.f || v.rotationX != 128/255.f) return 9;
      }
      if (data.vertices.size() != seen) return 10;
    }
    const QByteArrayView view(reinterpret_cast<const char *>(data.vertices.constData()),
                              data.vertices.size()*sizeof(gsw::PointCloudVertex));
    const auto preview = QCryptographicHash::hash(view, QCryptographicHash::Sha256).toHex();
    std::printf("%s %d %lld %lld %s %s %lld\n", argv[1], cap, static_cast<long long>(ns),
                static_cast<long long>(data.vertices.size()), hash.constData(), preview.constData(), cpuUs);
  }
  if (!file.open(QIODevice::ReadOnly) || file.readAll() != bytes) return 11;
}
