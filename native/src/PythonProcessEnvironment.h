#pragma once

#include "RuntimeComponentEnvironment.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

namespace gsw {
inline RuntimeComponentEnvironmentResult pythonProcessEnvironment(const QString &pythonPath) {
  QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
  const QString prefix = QFileInfo(pythonPath).absolutePath();
  const QStringList pathParts = {
      prefix,
      QDir(prefix).filePath(QStringLiteral("Library/mingw-w64/bin")),
      QDir(prefix).filePath(QStringLiteral("Library/usr/bin")),
      QDir(prefix).filePath(QStringLiteral("Library/bin")),
      QDir(prefix).filePath(QStringLiteral("Scripts")),
      QDir(prefix).filePath(QStringLiteral("bin")),
      environment.value(QStringLiteral("PATH"))};
  environment.insert(QStringLiteral("PATH"),
                     pathParts.join(QDir::listSeparator()));
  environment.insert(QStringLiteral("CONDA_PREFIX"), prefix);
  environment.insert(QStringLiteral("GAUSSIAN_SPLATTING_CONDA_PREFIX"), prefix);
  environment.insert(QStringLiteral("GS_CONDA_PREFIX"), prefix);
  environment.insert(QStringLiteral("PYTHONUTF8"), QStringLiteral("1"));
  environment.insert(QStringLiteral("PYTHONDONTWRITEBYTECODE"),
                     QStringLiteral("1"));
  return resolveRuntimeComponents(runtimeComponentInstallationRoot(QCoreApplication::applicationDirPath()), environment);
}

} // namespace gsw
