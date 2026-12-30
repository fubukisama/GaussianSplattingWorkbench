// Headless integration probe. Build instructions are in the RC64 native PLY report.
#include "PlyPointCloudLoader.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

namespace {
using namespace gsw;

bool create(const QString &path, const QByteArray &payload) {
  QFile file(path);
  return file.open(QIODevice::WriteOnly | QIODevice::NewOnly) &&
         file.write(payload) == payload.size() && file.flush();
}

QByteArray read(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

QByteArray points(char axis, bool upperFirst, bool list = false) {
  const QByteArray lower(1, axis);
  const QByteArray upper = lower.toUpper();
  QByteArray header = "ply\nformat ascii 1.0\nelement vertex 3\nproperty double ";
  header += (upperFirst ? upper : lower) + "\n";
  header += list ? "property list uchar double " : "property double ";
  header += (upperFirst ? lower : upper) + "\n";
  for (char name : QByteArray("xyz"))
    if (name != axis) header += "property double " + QByteArray(1, name) + "\n";
  header += "end_header\n";
  for (int i = 0; i != 3; ++i) {
    const auto large = QByteArray::number(1000 + 100 * i);
    const auto small = QByteArray::number(10 + i);
    header += (upperFirst ? large : small) + (list ? " 1 " : " ") +
              (upperFirst ? small : large) + " 2 3\n";
  }
  return header;
}

bool reject(const QString &path, const QByteArray &data, char axis) {
  if (!create(path, data)) return false;
  const auto loaded = PlyPointCloudLoader::load(path);
  QString error;
  PlyGeometryVisitor visitor;
  bool began = false;
  visitor.begin = [&](const PlySourceGeometry &) { began = true; return true; };
  const bool visited = PlyPointCloudLoader::visitSourceGeometry(path, visitor, error);
  QBitArray deleted(3);
  deleted.setBit(2);
  const QString target = path + ".copy.ply";
  QString copyError;
  const bool copied = PlyPointCloudLoader::writeFiltered(path, target, deleted, &copyError);
  return !loaded.isValid() && !visited && !began && !copied && !QFile::exists(target) &&
         !error.isEmpty() && error.contains(QStringLiteral("coordinate %1.").arg(QLatin1Char(axis))) &&
         loaded.error == error && copyError == error && read(path) == data;
}

bool gaussian(const QString &path, int dimensions, bool conflict) {
  QByteArray data = "ply\nformat ascii 1.0\nelement vertex 1\n";
  if (conflict) data += "property float X\n";
  for (const char *name : {"x", "y", "z", "f_dc_0", "f_dc_1", "f_dc_2",
                           "opacity", "scale_0", "scale_1", "scale_2",
                           "rot_0", "rot_1", "rot_2", "rot_3"}) {
    if (dimensions == 2 && QByteArray(name) == "scale_2") continue;
    data += "property float " + QByteArray(name) + "\n";
  }
  data += "end_header\n";
  if (conflict) data += "1000 ";
  data += "10 2 3 0 0 0 0 -2 -2 ";
  if (dimensions == 3) data += "-2 ";
  data += "1 0 0 0\n";
  if (!create(path, data)) return false;
  bool began = false, seen = false;
  PlyGaussianVisitor visitor;
  visitor.beginWithDimensions = [&](qint64 n, int degree, bool, int axes) {
    began = true;
    return n == 1 && degree == 0 && axes == dimensions;
  };
  visitor.gaussian = [&](qint64, const std::array<double, 86> &values) {
    seen = true;
    return values[0] == 10 && values[1] == 2 && values[2] == 3;
  };
  QString error;
  const bool ok = PlyPointCloudLoader::visitSourceGaussians(path, visitor, error);
  if (read(path) != data) return false;
  return conflict ? !ok && !began && !seen && !error.isEmpty() : ok && began && seen;
}

bool unique(const QString &source, const QString &target) {
  const QByteArray data =
      "ply\nformat ascii 1.0\nelement vertex 3\nproperty double Z\nproperty double X\n"
      "property double y\nproperty float x_error\nproperty uchar Tag\nproperty uchar tag\n"
      "end_header\n3 10 2 0 1 2\n6 11 4 1 3 4\n9 12 8 2 5 6\n";
  if (!create(source, data)) return false;
  const auto loaded = PlyPointCloudLoader::load(source);
  QBitArray deleted(3);
  deleted.setBit(2);
  QString error;
  if (!loaded.isValid() || loaded.sourceVertexCount != 3 ||
      !PlyPointCloudLoader::writeFiltered(source, target, deleted, &error)) return false;
  const auto saved = PlyPointCloudLoader::load(target);
  return saved.isValid() && saved.sourceVertexCount == 2 &&
         saved.coordinates.globalMinimum.x == 10 && saved.coordinates.globalMaximum.x == 11 &&
         read(target).endsWith("3 10 2 0 1 2\n6 11 4 1 3 4\n") && read(source) == data;
}
} // namespace

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  QTemporaryDir folder;
  if (!folder.isValid()) return 2;
  int count = 0, failed = 0;
  const auto check = [&](bool ok, const QString &name) {
    ++count;
    if (!ok) { ++failed; std::fprintf(stderr, "FAIL %s\n", qPrintable(name)); }
  };
  for (char axis : QByteArray("xyz")) {
    for (bool upper : {false, true}) {
      const auto name = QStringLiteral("%1-%2.ply").arg(QLatin1Char(axis)).arg(int(upper));
      check(reject(folder.filePath(name), points(axis, upper), axis), name);
    }
  }
  check(reject(folder.filePath("list.ply"), points('y', false, true), 'y'), "scalar/list");
  for (int dims : {2, 3}) {
    for (bool conflict : {false, true}) {
      const auto name = QStringLiteral("gs-%1-%2.ply").arg(dims).arg(int(conflict));
      check(gaussian(folder.filePath(name), dims, conflict), name);
    }
  }
  check(unique(folder.filePath("unique.ply"), folder.filePath("x-0.ply.copy.ply")), "retry");
  std::printf("%d/%d passed\n", count - failed, count);
  return failed ? 1 : 0;
}
