// RC104 synthetic fixture adapter only. Run through the adjacent Python test in a fresh directory.
#include "ModelExport.h"
#include "PlyPointCloudLoader.h"
#include "SpzIO.h"
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <cstdio>

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  const auto args = app.arguments();
  QFile marker("rc104.synthetic");
  if (args.size() != 4 || !marker.open(QIODevice::ReadOnly) ||
      marker.readAll() != "RC104 synthetic only\n") return 64;
  const auto op = args.at(1);
  const auto src = QStringLiteral("source.ply"), packet = QStringLiteral("packet.spz");
  const auto work = QStringLiteral("work.ply");
  for (const auto &p : {src, packet, work}) if (QFileInfo(p).isSymLink()) return 64;
  if (op == "check2d") {
    const auto p = gsw::PlyPointCloudLoader::load(src, 64);
    return p.isValid() && p.hasSurfelAttributes ? 0 : 66;
  }
  const bool stop = op.startsWith("cancel-");
  const bool alias = op.startsWith("alias-");
  auto cancel = [stop](int progress) { return stop && progress >= 99; };
  gsw::ModelExportResult result;
  if (op == "export" || op == "cancel-export" || op == "alias-export") {
    gsw::ModelExportOptions options;
    options.sourcePath = src;
    options.destinationPath = alias ? src : packet;
    options.format = gsw::ModelExportFormat::Spz;
    options.spzVersion = args.at(2).toInt();
    options.spzQuality = args.at(3).toInt();
    options.progress = cancel;
    result = gsw::exportModelFile(options);
  } else if (op == "import" || op == "cancel-import" || op == "alias-import") {
    result = gsw::importSpzToPly(packet, alias ? packet : work, cancel);
    if (result.success) {
      const auto p = gsw::PlyPointCloudLoader::load(work, 64);
      if (!p.isValid() || !p.hasGaussianAttributes || p.hasSurfelAttributes) return 66;
      std::printf("%lld\n", static_cast<long long>(p.sourceVertexCount));
    }
  } else return 64;
  if (result.success) return result.cancelled ? 66 : 0;
  if (result.cancelled) return 3;
  if (result.error.isEmpty()) return 66;
  std::fprintf(stderr, "adapter: %s\n", result.error.toUtf8().constData());
  return 2;
}
