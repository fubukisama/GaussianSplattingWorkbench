// Test only. Obtain the exact station bytes from the desktop import API.
#include "PtxImport.h"
#include <QCoreApplication>
#include <QFile>

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  const auto args = app.arguments();
  if (args.size() != 4) return 2;
  QTemporaryDir tmp;
  if (!tmp.isValid()) return 2;
  const int station = args[2].toInt();
  const auto result = gsw::ptx::readCyclone(args[1], tmp.path());
  if (!result.stage || result.cancelled || !result.error.isEmpty() ||
      station < 1 || station > result.layers.size()) return 2;
  return QFile::copy(result.layers.at(station - 1).path, args[3]) ? 0 : 2;
}
