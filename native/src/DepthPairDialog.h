#pragma once

#include "RuntimeComponentEnvironment.h"
#include <functional>

class QMenu;
class QWidget;

namespace gsw {
// The dialog receives only a read-only directory exclusion and the existing
// Python environment factory. It cannot edit or open the current document.
void addDepthPairAction(QMenu *menu, QWidget *owner,
                        std::function<QString()> currentProjectRoot,
                        RuntimeComponentEnvironmentResult (*environment)(const QString &));

// MainWindow.cpp owns the configured Python environment factory.
void addWorkbenchDepthPairAction(QMenu *menu, QWidget *owner,
                                 std::function<QString()> currentProjectRoot);
} // namespace gsw
