// Synthetic, headless adapter. Run only through the adjacent Python test.
#include "PlyPointCloudLoader.h"
#include "SpzIO.h"
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTranslator>
#include <cstdio>

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  const auto args = app.arguments();
  QFile marker("rc151.synthetic");
  if (args.size()!=3 || !marker.open(QIODevice::ReadOnly) ||
      marker.readAll()!="RC151 synthetic only\n") return 64;
  const auto op = args.at(1);
  if (op!="import" && op!="alias" && op!="cancel") return 64;
  const auto src = QStringLiteral("packet.spz"), out = QStringLiteral("work.ply");
  if (QFileInfo(src).isSymLink() || QFileInfo(out).isSymLink()) return 64;
  QTranslator translator;
  if (!translator.load(args.at(2)) || !app.installTranslator(&translator)) return 64;
  int last = -1;
  const auto r = gsw::importSpzToPly(src, op=="alias" ? src : out, [&](int n) {
    last=n;
    return op=="cancel" && n>=99;
  });
  int reopened = 0;
  if (r.success) {
    const auto p = gsw::PlyPointCloudLoader::load(out,64);
    if (!p.isValid() || !p.hasGaussianAttributes || p.hasSurfelAttributes ||
        p.sourceVertexCount!=3) return 66;
    reopened = int(p.sourceVertexCount);
  }
  const QJsonObject status{{"success",r.success},{"cancelled",r.cancelled},
      {"error",r.error},{"lastProgress",last},{"reopenedGaussians",reopened}};
  std::puts(QJsonDocument(status).toJson(QJsonDocument::Compact).constData());
  return r.success ? 0 : (r.cancelled ? 3 : 2);
}
