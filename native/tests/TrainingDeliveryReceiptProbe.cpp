// Headless regression probe for a synthetic output directory. It never
// publishes a delivery, changes a receipt or recalculates training state.
// Usage: delivery-probe ITERATION select|skip OUTPUT_DIR [OUTPUT_DIR ...]
#include "ModelExport.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <cstdio>

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  const auto args = app.arguments();
  if (args.size() < 4) return 2;
  bool ok = false;
  const int iteration = args.at(1).toInt(&ok);
  const bool select = args.at(2) == QStringLiteral("select");
  if (!ok || iteration < 1 || (!select && args.at(2) != QStringLiteral("skip"))) return 2;
  int mismatches = 0;
  for (int i = 3; i < args.size(); ++i) {
    const QDir root(args.at(i));
    if (!QFileInfo(root.filePath(QStringLiteral("model-delivery.json"))).isFile()) return 2;
    const bool selected = !gsw::verifiedTrainingDeliveryPath(root.absolutePath(), iteration).isEmpty();
    if (selected != select) {
      std::fprintf(stderr, "Receipt %d: unexpected automatic selection state\n", i - 2);
      ++mismatches;
    }
  }
  return mismatches ? 1 : 0;
}
