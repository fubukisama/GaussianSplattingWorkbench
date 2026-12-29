#include "MultiSceneSmokeTest.h"
#include "AppLanguage.h"
#include "MainWindow.h"
#include "NativeViewport.h"
#include "WorkspaceDocument.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDebug>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QKeyEvent>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QScopeGuard>
#include <QSettings>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QWheelEvent>

#include <functional>

namespace gsw {
namespace {
bool waitUntil(const std::function<bool()> &predicate, int timeout = 5000) {
  QElapsedTimer timer;
  timer.start();
  while (!predicate() && timer.elapsed() < timeout) {
    QEventLoop loop;
    QTimer::singleShot(20, &loop, &QEventLoop::quit);
    loop.exec();
  }
  return predicate();
}

struct ColorFootprint {
  int count = 0;
  int interiorCount = 0;
  QPointF center;
  QPointF interiorCenter;
};

ColorFootprint footprint(const QImage &image, bool red) {
  ColorFootprint result;
  const qsizetype stride = image.width();
  QVector<quint8> mask(stride * image.height(), 0);
  // Ignore toolbars, labels and the navigation gizmo at the image edges.
  for (int y = 100; y < image.height() - 100; ++y) {
    for (int x = 120; x < image.width() - 140; ++x) {
      const QColor c = image.pixelColor(x, y);
      const int primary = red ? c.red() : c.blue();
      const int secondary = red ? c.blue() : c.red();
      if (primary > 70 && primary > secondary * 2 && primary > c.green() * 2) {
        ++result.count;
        result.center += QPointF(x, y);
        mask[qsizetype(y) * stride + x] = 1;
      }
    }
  }
  // Thin reference axes and transform handles have the same axis colors as
  // these fixtures. Their global color centroid can lie outside the mesh on
  // a differently sized CI viewport. Erode to a genuine 9x9 model interior;
  // keep the real mouse event and active-object assertions unchanged.
  constexpr int inset = 4;
  for (int y = 100 + inset; y < image.height() - 100 - inset; ++y) {
    for (int x = 120 + inset; x < image.width() - 140 - inset; ++x) {
      if (!mask[qsizetype(y) * stride + x]) continue;
      bool interior = true;
      for (int dy = -inset; dy <= inset && interior; ++dy)
        for (int dx = -inset; dx <= inset; ++dx)
          if (!mask[qsizetype(y + dy) * stride + x + dx]) { interior = false; break; }
      if (!interior) continue;
      ++result.interiorCount;
      result.interiorCenter += QPointF(x, y);
    }
  }
  if (result.count > 0) result.center /= result.count;
  if (result.interiorCount > 0) result.interiorCenter /= result.interiorCount;
  return result;
}
}

bool runMultiSceneSmokeTest(MainWindow &window) {
  auto *viewport = qobject_cast<NativeViewport *>(window.centralWidget());
  auto *document = window.findChild<WorkspaceDocument *>();
  QTemporaryDir temporary;
  if (!viewport || !document || !temporary.isValid()) return false;
  const auto check = [](bool success, const char *message) {
    if (!success) qCritical() << "MULTI_SCENE FAIL:" << message;
    return success;
  };
  // Two differently colored cubes, with different source-coordinate origins.
  QStringList files;
  for (int model = 0; model < 3; ++model) {
    QFile file(QDir(temporary.path()).filePath(QString("model-%1.ply").arg(model)));
    if (!file.open(QIODevice::WriteOnly)) return false;
    QByteArray ply("ply\nformat ascii 1.0\nelement vertex 8\nproperty float x\nproperty float y\nproperty float z\nproperty uchar red\nproperty uchar green\nproperty uchar blue\nelement face 6\nproperty list uchar int vertex_indices\nend_header\n");
    for (int vertex = 0; vertex < 8; ++vertex) {
      ply += QString("%1 %2 %3 %4\n")
          .arg((vertex & 1 ? 1 : -1) + (model == 1 ? 3 : -3))
          .arg(vertex & 2 ? 1 : -1).arg(vertex & 4 ? 1 : -1)
          .arg(model == 1 ? "20 20 240" : "240 20 20").toUtf8();
    }
    ply += "4 0 1 3 2\n4 4 6 7 5\n4 0 4 5 1\n4 2 3 7 6\n4 0 2 6 4\n4 1 5 7 3\n";
    file.write(ply);
    files.append(file.fileName());
  }
  QString error;
  const QString working = QDir(temporary.path()).filePath("working");
  if (!QDir().mkpath(working) || !document->createUntitled(working, "Multi-scene smoke", &error)) return false;
  if (!check(window.importSceneFile(files[0]), "first import")) return false;
  const QString first = document->activeSceneId();
  if (!check(waitUntil([&] { return viewport->meshRenderingAvailable(); }), "first mesh load")) return false;
  // Exercise the actual editing guard with a loaded model, including a modal
  // edit already in flight. Settings are isolated by the smoke-test launcher.
  auto *lockTools = window.findChild<QAction *>("lockEditToolsAction");
  if (!check(lockTools && !lockTools->isChecked(), "editing initially unlocked")) return false;
  const auto sendKey = [&](int code, const QString &text = {}, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    QKeyEvent event(QEvent::KeyPress, code, modifiers, text);
    QApplication::sendEvent(viewport, &event);
  };
  (void)viewport->focusModel();
  viewport->setModelGizmoMode(TransformGizmoMode::Transform);
  const auto originalCollection = document->sceneCollectionJson();
  const auto originalSelection = viewport->selectedSceneIds();
  sendKey(Qt::Key_G); sendKey(Qt::Key_X); sendKey(Qt::Key_2, "2");
  if (!check(viewport->modelTransformActive() && !viewport->modelTranslation().isNull(),
             "pending transform changes preview")) return false;
  const auto gizmoBeforeLock = viewport->modelGizmoMode();
  lockTools->setChecked(true);
  if (!check(viewport->editToolsLocked() && !viewport->modelTransformActive() &&
             viewport->modelTranslation().isNull(), "lock rolls back uncommitted transform")) return false;
  if (!check(viewport->selectedSceneIds() == originalSelection &&
             viewport->modelGizmoMode() == gizmoBeforeLock, "lock preserves selection and gizmo mode")) return false;
  if (!check(document->sceneCollectionJson() == originalCollection &&
             QSettings().value("view/editToolsLocked").toBool(), "lock leaves document unchanged and persists preference")) return false;
  for (const char *name : {"moveModelAction", "rotateModelAction", "scaleModelAction"}) {
    auto *action = window.findChild<QAction *>(name);
    if (!check(action && !action->isEnabled(), "transform action disabled while locked")) return false;
    action->trigger();
  }
  auto *findModel = window.findChild<QAction *>("findModelAction");
  if (!check(findModel && findModel->isEnabled(), "Find Model stays enabled")) return false;
  findModel->trigger();
  for (int code : {Qt::Key_G, Qt::Key_R, Qt::Key_S, Qt::Key_Delete, Qt::Key_Escape}) sendKey(code);
  sendKey(Qt::Key_A, "a", Qt::ControlModifier);
  viewport->selectModelForMove(); viewport->selectModelForRotate(); viewport->selectModelForScale();
  viewport->setInteractionMode(NativeViewport::InteractionMode::Rectangle);
  viewport->setModelGizmoMode(TransformGizmoMode::Rotate);
  viewport->deleteSelection(); viewport->invertSelection(); viewport->undoEdit(); viewport->redoEdit();
  if (!check(!viewport->modelTransformActive() && viewport->selectedSceneIds() == originalSelection &&
             viewport->modelGizmoMode() == gizmoBeforeLock &&
             document->sceneCollectionJson() == originalCollection, "keys and direct edit entry points are blocked")) return false;
  const auto drag = [&](const QPointF &start, const QPointF &delta, Qt::MouseButton button,
                        Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    const QPointF end = start + delta;
    QMouseEvent down(QEvent::MouseButtonPress, start, viewport->mapToGlobal(start.toPoint()), button, button, modifiers);
    QMouseEvent move(QEvent::MouseMove, end, viewport->mapToGlobal(end.toPoint()), Qt::NoButton, button, modifiers);
    QMouseEvent up(QEvent::MouseButtonRelease, end, viewport->mapToGlobal(end.toPoint()), button, Qt::NoButton, modifiers);
    QApplication::sendEvent(viewport, &down);
    QApplication::sendEvent(viewport, &move);
    QApplication::sendEvent(viewport, &up);
  };
  const QPointF inspectCenter = viewport->rect().center();
  const auto oldAngles = viewport->viewOrbitAngles();
  drag(inspectCenter, {40, 20}, Qt::LeftButton);
  if (!check(viewport->viewOrbitAngles() != oldAngles && !viewport->modelTransformActive() &&
             viewport->selectedSceneIds() == originalSelection,
             "drag through hidden center gizmo orbits without editing or deselecting")) return false;
  const auto oldTarget = viewport->viewTarget();
  drag(inspectCenter, {20, -10}, Qt::RightButton);
  if (!check(viewport->viewTarget() != oldTarget, "locked view still pans")) return false;
  const float oldDistance = viewport->viewDistance();
  QWheelEvent inspectZoom(inspectCenter, viewport->mapToGlobal(inspectCenter.toPoint()), {}, {0, 120},
                          Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
  QApplication::sendEvent(viewport, &inspectZoom);
  if (!check(viewport->viewDistance() != oldDistance && document->sceneCollectionJson() == originalCollection,
             "locked view zooms without changing model transforms")) return false;
  // Model-selection visuals (including gizmos/bounds/tint) must be absent,
  // rather than merely having inactive hit targets over the inspected model.
  const QImage lockedFrame = viewport->grabFramebuffer();
  viewport->clearSelection();
  const QImage unselectedFrame = viewport->grabFramebuffer();
  const QRect body(10, 90, lockedFrame.width() - 20, lockedFrame.height() - 200);
  if (!check(lockedFrame.copy(body) == unselectedFrame.copy(body), "lock hides selection overlays and tint")) return false;
  viewport->setSceneSelection(originalSelection, first);
  lockTools->setChecked(false);
  if (!check(!viewport->editToolsLocked() && !QSettings().value("view/editToolsLocked").toBool() &&
             viewport->modelSelected() && viewport->modelGizmoMode() == gizmoBeforeLock,
             "unlock restores selected model and tool mode")) return false;
  sendKey(Qt::Key_G); sendKey(Qt::Key_X); sendKey(Qt::Key_2, "2"); sendKey(Qt::Key_Return);
  const auto movedCollection = document->sceneCollectionJson();
  if (!check(movedCollection != originalCollection, "editing works again after unlock")) return false;
  lockTools->setChecked(true);
  viewport->undoEdit();
  if (!check(document->sceneCollectionJson() == movedCollection, "lock also blocks undo of committed transforms")) return false;
  lockTools->setChecked(false);
  viewport->undoEdit();
  if (!check(document->sceneCollectionJson() == originalCollection, "unlock retains undo history")) return false;
  // Pure observation: a real surface double-click changes only the camera's
  // pivot. For this top view, the visible cube face is exactly source Z=1.
  viewport->setAxisView(NavigationAxis::PositiveZ);
  waitUntil([&] { return false; }, 400);
  (void)viewport->focusModel();
  lockTools->setChecked(true);
  if (!check(viewport->observationTrackballVisible(), "trackball available only for pure observation")) return false;
  const auto cameraBeforeCenter = viewport->viewOrbitAngles();
  const float distanceBeforeCenter = viewport->viewDistance();
  const bool projectionBeforeCenter = viewport->orthographicProjection();
  const QPointF surfacePoint = QPointF(viewport->rect().center()) + QPointF(18, 12);
  QMouseEvent doubleClick(QEvent::MouseButtonDblClick, surfacePoint,
      viewport->mapToGlobal(surfacePoint.toPoint()), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(viewport, &doubleClick);
  if (!check(std::abs(viewport->viewTarget().z() - 1.0F) < 0.02F &&
             viewport->viewTarget().x() > -4 && viewport->viewTarget().x() < -2 &&
             viewport->viewOrbitAngles() == cameraBeforeCenter && viewport->viewDistance() == distanceBeforeCenter &&
             viewport->orthographicProjection() == projectionBeforeCenter &&
             document->sceneCollectionJson() == originalCollection && viewport->selectedSceneIds() == originalSelection,
             "double-click unprojects visible surface without changing model, zoom, projection or selection")) return false;
  const auto centeredTarget = viewport->viewTarget();
  if (!check(!viewport->centerObservationAt({-10, -10}) && viewport->viewTarget() == centeredTarget,
             "miss leaves rotation center unchanged")) return false;
  const auto modifierAngles = viewport->viewOrbitAngles();
  drag(surfacePoint, {14, -9}, Qt::LeftButton, Qt::ControlModifier);
  if (!check(viewport->viewTarget() != centeredTarget && viewport->viewOrbitAngles() == modifierAngles,
             "Ctrl plus left drag pans without rotating")) return false;
  const float modifierDistance = viewport->viewDistance();
  const auto modifierTarget = viewport->viewTarget();
  drag(surfacePoint, {0, 20}, Qt::LeftButton, Qt::ShiftModifier);
  if (!check(viewport->viewDistance() != modifierDistance && viewport->viewTarget() == modifierTarget &&
             viewport->viewOrbitAngles() == modifierAngles, "Shift plus left drag zooms without panning")) return false;
  const QPointF ballCenter = viewport->rect().center();
  const qreal radius = std::min(viewport->width(), viewport->height()) * 0.12;
  const auto orbitBefore = orbitFrame(viewport->viewOrbitAngles());
  drag(ballCenter + QPointF(radius * 1.5, 0), {-radius * 1.5, -radius * 1.5}, Qt::LeftButton);
  if (!check((orbitFrame(viewport->viewOrbitAngles()).cameraOffsetDirection - orbitBefore.cameraOffsetDirection).length() > 0.01F &&
             viewport->viewTarget() == modifierTarget && document->sceneCollectionJson() == originalCollection,
             "outside trackball freely orbits around the chosen pivot instead of only rolling")) return false;
  auto *showTrackball = window.findChild<QAction *>("observationTrackballAction");
  if (!check(showTrackball != nullptr, "trackball visibility action")) return false;
  showTrackball->setChecked(false);
  if (!check(!viewport->observationTrackballVisible() && viewport->editToolsLocked(), "hiding trackball does not unlock editing")) return false;
  showTrackball->setChecked(true);
  lockTools->setChecked(false);
  if (!check(!viewport->observationTrackballVisible(), "model editing does not show observation trackball")) return false;
  // Restore the ordinary import test's unselected viewport.
  viewport->clearSelection();
  viewport->resetCamera();
  qInfo() << "EDIT_LOCK PASS: cancel, input guard, navigation, clean rendering, persistence and undo";
  qInfo() << "OBSERVATION_NAVIGATION PASS: trackball, unrestricted orbit, surface-depth double-click, misses, visibility and model isolation";
  bool dialogSeen = false;
  const auto chooseImport = [&](int index, const QString &buttonName) {
    dialogSeen = false;
    QTimer clickTimer;
    clickTimer.setInterval(10);
    QObject::connect(&clickTimer, &QTimer::timeout, &window, [&] {
      auto *box = window.findChild<QMessageBox *>("sceneImportChoiceDialog");
      if (!box) return;
      auto *button = box->findChild<QAbstractButton *>(buttonName);
      if (!button) { box->reject(); return; }
      dialogSeen = true;
      button->click();
      clickTimer.stop();
    });
    clickTimer.start();
    QTimer::singleShot(2000, &clickTimer, [&] {
      if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) box->reject();
    });
    return window.importSceneFile(files[index]);
  };
  if (!check(chooseImport(1, "appendSceneButton") && dialogSeen, "append choice")) return false;
  const QString second = document->activeSceneId();
  if (!check(document->sceneObjects().size() == 2 && viewport->sceneObjectCount() == 2 && first != second,
             "two independent objects")) return false;
  if (!check(waitUntil([&] { return viewport->meshRenderingAvailable(); }), "second mesh load")) return false;
  viewport->setAxisView(NavigationAxis::PositiveZ);
  waitUntil([&] { return false; }, 400);
  // Fit both cubes using the ordinary wheel navigation, not a test camera.
  const QPointF center = viewport->rect().center();
  QWheelEvent zoom(center, viewport->mapToGlobal(center.toPoint()), {}, {0, -600},
                   Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
  QApplication::sendEvent(viewport, &zoom);
  QImage frame;
  if (!check(waitUntil([&] {
        frame = viewport->grabFramebuffer();
        return footprint(frame, true).interiorCount > 500 && footprint(frame, false).interiorCount > 500;
      }), "both meshes visible in the same framebuffer")) return false;
  const QString capture = qEnvironmentVariable("GSW_MULTI_SCENE_CAPTURE");
  if (!capture.isEmpty()) frame.save(capture);
  // Click real red geometry rather than its bounding rectangle or the tree.
  const QPointF red = footprint(frame, true).interiorCenter / viewport->devicePixelRatioF();
  QMouseEvent press(QEvent::MouseButtonPress, red, viewport->mapToGlobal(red.toPoint()),
                    Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
  QMouseEvent release(QEvent::MouseButtonRelease, red, viewport->mapToGlobal(red.toPoint()),
                      Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
  QApplication::sendEvent(viewport, &press);
  QApplication::sendEvent(viewport, &release);
  if (!check(document->activeSceneId() == first && viewport->activeSceneId() == first,
             "geometry click activates the old model")) return false;
  const auto key = [&](int code, const QString &text = {}, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    QKeyEvent event(QEvent::KeyPress, code, modifiers, text);
    QApplication::sendEvent(viewport, &event);
  };
  const QPointF blue = footprint(frame, false).interiorCenter / viewport->devicePixelRatioF();
  const auto click = [&](const QPointF &point, Qt::KeyboardModifiers modifiers) {
    QMouseEvent down(QEvent::MouseButtonPress, point, viewport->mapToGlobal(point.toPoint()),
                      Qt::LeftButton, Qt::LeftButton, modifiers);
    QMouseEvent up(QEvent::MouseButtonRelease, point, viewport->mapToGlobal(point.toPoint()),
                    Qt::LeftButton, Qt::NoButton, modifiers);
    QApplication::sendEvent(viewport, &down);
    QApplication::sendEvent(viewport, &up);
  };
  click(blue, Qt::ControlModifier);
  if (!check(viewport->selectedModelCount() == 2, "Ctrl click adds another model")) return false;
  click(blue, Qt::ControlModifier);
  if (!check(viewport->selectedModelCount() == 1 && viewport->selectedSceneIds().contains(first),
             "Ctrl click removes just the clicked model")) return false;
  key(Qt::Key_A, "a", Qt::ControlModifier);
  if (!check(viewport->selectedModelCount() == 2, "Ctrl+A selects all models")) return false;
  auto *tree = window.findChild<QTreeWidget *>("projectTree");
  if (!check(tree != nullptr, "project tree available")) return false;
  const auto treeClick = [&](const QString &id, Qt::KeyboardModifiers modifiers) {
    for (QTreeWidgetItemIterator it(tree); *it; ++it) {
      if ((*it)->data(0, Qt::UserRole + 2).toString() != id) continue;
      tree->scrollToItem(*it);
      // Qt's visualItemRect spans every column. Target the name cell, not
      // the independent eye cell, even in a narrow dock with deep indentation.
      const QPointF point = tree->visualRect(tree->indexFromItem(*it, 0)).center();
      if (!check(tree->indexAt(point.toPoint()).column() == 0 && tree->itemAt(point.toPoint()) == *it,
                 "tree selection input targets the model name cell")) return;
      QMouseEvent down(QEvent::MouseButtonPress, point, tree->viewport()->mapToGlobal(point.toPoint()),
                        Qt::LeftButton, Qt::LeftButton, modifiers);
      QMouseEvent up(QEvent::MouseButtonRelease, point, tree->viewport()->mapToGlobal(point.toPoint()),
                      Qt::LeftButton, Qt::NoButton, modifiers);
      QApplication::sendEvent(tree->viewport(), &down);
      QApplication::sendEvent(tree->viewport(), &up);
      return;
    }
  };
  treeClick(first, Qt::NoModifier);
  treeClick(second, Qt::ShiftModifier);
  if (!check(viewport->selectedModelCount() == 2 && tree->selectedItems().size() == 2,
             "Shift tree range selection survives active-object changes")) return false;
  treeClick(second, Qt::ControlModifier);
  if (!check(viewport->selectedModelCount() == 1 && viewport->selectedSceneIds().contains(first),
             "Ctrl tree click removes only one model")) return false;
  treeClick(second, Qt::ControlModifier);
  if (!check(viewport->selectedModelCount() == 2, "Ctrl tree click adds one model")) return false;
  if (!capture.isEmpty()) viewport->grabFramebuffer().save(capture + ".selected.png");
  const auto close = [](QVector3D actual, QVector3D expected) { return (actual - expected).length() < 0.001F; };
  key(Qt::Key_G); key(Qt::Key_X); key(Qt::Key_2, "2"); key(Qt::Key_Return);
  if (!check(close(document->sceneObjects()[0].translation, {2,0,0}) &&
             close(document->sceneObjects()[1].translation, {2,0,0}), "G X moves both models")) return false;
  viewport->undoEdit();
  if (!check(close(document->sceneObjects()[0].translation, {}) &&
             close(document->sceneObjects()[1].translation, {}), "one undo restores entire group")) return false;
  viewport->redoEdit();
  if (!check(close(document->sceneObjects()[0].translation, {2,0,0}) &&
             close(document->sceneObjects()[1].translation, {2,0,0}), "one redo restores entire group")) return false;
  viewport->undoEdit();
  key(Qt::Key_R); key(Qt::Key_Z); key(Qt::Key_9, "9"); key(Qt::Key_0, "0"); key(Qt::Key_Return);
  if (!check(close(document->sceneObjects()[0].translation, {3,-3,0}) &&
             close(document->sceneObjects()[1].translation, {-3,3,0}) &&
             rotationsEquivalent(document->sceneObjects()[0].rotation, document->sceneObjects()[1].rotation),
             "R Z rotates around a shared pivot, preserving relative positions")) return false;
  viewport->undoEdit();
  key(Qt::Key_S); key(Qt::Key_2, "2"); key(Qt::Key_Return);
  if (!check(close(document->sceneObjects()[0].translation, {-3,0,0}) &&
             close(document->sceneObjects()[1].translation, {3,0,0}) &&
             close(document->sceneObjects()[0].scale, {2,2,2}) && close(document->sceneObjects()[1].scale, {2,2,2}),
             "S scales the group around its shared pivot")) return false;
  viewport->undoEdit();
  const auto oldSteps = viewport->editHistory();
  const auto oldPosition = viewport->editHistoryPosition();
  auto *scaleTool = window.findChild<QAction *>("scaleModelAction");
  key(Qt::Key_G); key(Qt::Key_X); key(Qt::Key_2, "2");
  if (!check(scaleTool && scaleTool->isEnabled() && !close(viewport->modelTranslation(), {}),
             "preview a group move before switching tools")) return false;
  scaleTool->trigger();
  key(Qt::Key_Escape);
  const auto layersAfterCancel = viewport->modelCollectionLayers();
  if (!check(layersAfterCancel.size() == 2 &&
             close(layersAfterCancel[0].model.transform.translation, {}) &&
             close(layersAfterCancel[1].model.transform.translation, {}) &&
             viewport->editHistoryPosition() == oldPosition && viewport->editHistory() == oldSteps,
             "switching tools cancels both previews and preserves redo")) return false;
  key(Qt::Key_G); key(Qt::Key_X); key(Qt::Key_8, "8"); key(Qt::Key_Escape);
  if (!check(close(viewport->modelTranslation(), {}) && close(document->sceneObjects()[0].translation, {}) &&
             close(document->sceneObjects()[1].translation, {}), "Esc cancels entire group without persisting")) return false;
  viewport->activateSceneObject(first);
  if (!check(close(viewport->modelTranslation(), {}), "cancel restored first runtime transform")) return false;
  viewport->activateSceneObject(second);
  if (!check(close(viewport->modelTranslation(), {}), "cancel restored second runtime transform")) return false;
  const auto unitTransforms = document->sceneObjects();
  auto smallTransforms = unitTransforms;
  smallTransforms[0].scale = {0.03F, 0.03F, 0.03F};
  smallTransforms[1].scale = {0.06F, 0.06F, 0.06F};
  if (!document->setSceneObjectTransforms(smallTransforms, &error) ||
      !viewport->setSceneSelection({first, second}, first)) return false;
  key(Qt::Key_S); key(Qt::Key_0, "0"); key(Qt::Key_Period, ".");
  key(Qt::Key_0, "0"); key(Qt::Key_0, "0"); key(Qt::Key_0, "0"); key(Qt::Key_1, "1"); key(Qt::Key_Return);
  if (!check(document->sceneObjects()[0].scale.x() >= 1.0e-4F &&
             document->sceneObjects()[0].scale.x() < 1.001e-4F &&
             std::abs(document->sceneObjects()[1].scale.x() / document->sceneObjects()[0].scale.x() - 2.0F) < 1.0e-5F,
             "minimum scale clamps the common factor without resetting members")) return false;
  auto largeTransforms = unitTransforms;
  largeTransforms[0].scale = {3000, 3000, 3000};
  largeTransforms[1].scale = {1500, 1500, 1500};
  if (!document->setSceneObjectTransforms(largeTransforms, &error)) return false;
  key(Qt::Key_S); key(Qt::Key_1, "1"); key(Qt::Key_0, "0"); key(Qt::Key_Return);
  if (!check(document->sceneObjects()[0].scale.x() <= 10000 && document->sceneObjects()[0].scale.x() > 9999 &&
             std::abs(document->sceneObjects()[0].scale.x() / document->sceneObjects()[1].scale.x() - 2.0F) < 1.0e-5F,
             "maximum scale preserves proportions for every selected member")) return false;
  if (!document->setSceneObjectTransforms(unitTransforms, &error)) return false;
  // Reset to the first object for the independent replacement checks below.
  viewport->activateSceneObject(first);
  document->setSceneTransform({0, 0, 2}, QQuaternion::fromAxisAndAngle(0, 0, 1, 25), {1, 1, 1}, &error);
  if (!check(document->sceneObjects()[1].translation.isNull(), "independent transforms")) return false;
  const auto before = document->sceneCollectionJson();
  if (!check(!chooseImport(2, "cancelSceneImportButton") && dialogSeen &&
             document->sceneCollectionJson() == before, "cancel leaves both models untouched")) return false;
  if (!check(chooseImport(2, "replaceSceneButton") && dialogSeen &&
             document->sceneObjects().size() == 2 && document->sceneObjects()[1].path == files[1] &&
             document->activeSceneId() == first && document->scenePath() == files[2],
             "replace affects only the active model")) return false;
  if (!check(waitUntil([&] { return viewport->meshRenderingAvailable(); }), "replacement mesh load")) return false;
  const QString saved = QDir(temporary.path()).filePath("multi.gsw.json");
  if (!check(document->saveManifest(saved, &error), qPrintable("save collection: " + error))) return false;
  if (!check(document->load(saved, &error), "reopen collection")) return false;
  if (!check(document->sceneObjects().size() == 2 && viewport->sceneObjectCount() == 2,
             "both restored after reopen")) return false;
  // Repeated rapid replacement exercises cancellation of obsolete async loads.
  document->setScenePath(files[0], &error);
  document->setScenePath(files[2], &error);
  document->setScenePath(files[0], &error);
  if (!check(waitUntil([&] { return viewport->scenePath() == files[0] && viewport->meshRenderingAvailable(); }),
             "rapid replacement preserves the latest source")) return false;
  if (!check(chooseImport(2, "appendSceneButton") && waitUntil([&] { return viewport->meshRenderingAvailable(); }),
             "third object imported for partial-selection regression")) return false;
  const QString third = document->activeSceneId();
  if (!check(viewport->setSceneSelection({first, second}, first), "select two out of three")) return false;
  key(Qt::Key_G); key(Qt::Key_X); key(Qt::Key_2, "2"); key(Qt::Key_Return);
  if (!check(close(document->sceneObjects()[0].translation, {2,0,0}) &&
             close(document->sceneObjects()[1].translation, {2,0,0}) &&
             close(document->sceneObjects()[2].translation, {}), "unselected third object stays unchanged")) return false;
  viewport->activateSceneObject(third);
  auto *undo = window.findChild<QAction *>("undoEditAction");
  auto *redo = window.findChild<QAction *>("redoEditAction");
  if (!check(undo && redo && undo->isEnabled() &&
             undo->toolTip().contains(QFileInfo(files[0]).fileName()) &&
             undo->toolTip().contains(QFileInfo(files[1]).fileName()) &&
             !undo->toolTip().contains(QFileInfo(files[2]).fileName()),
             "undo names the original group after activating a different object")) return false;
  viewport->undoEdit();
  if (!check(close(document->sceneObjects()[0].translation, {}) &&
             close(document->sceneObjects()[1].translation, {}) && close(viewport->modelTranslation(), {}),
             "group undo works after changing the selection")) return false;
  viewport->redoEdit();
  if (!check(close(document->sceneObjects()[0].translation, {2,0,0}) &&
             close(document->sceneObjects()[1].translation, {2,0,0}) && close(viewport->modelTranslation(), {}),
             "group redo works after changing the selection")) return false;
  if (!check(document->saveManifest(saved, &error) && document->load(saved, &error) &&
             close(document->sceneObjects()[0].translation, {2,0,0}) &&
             close(document->sceneObjects()[1].translation, {2,0,0}) &&
             close(document->sceneObjects()[2].translation, {}), "group transforms survive save/reopen")) return false;
  viewport->resetProjectSession();
  if (!check(viewport->editHistory().isEmpty() && viewport->editHistoryPosition() == 0 &&
             viewport->selectedModelCount() <= 1 && viewport->activeSceneId() == third,
             "an explicit project transition drops the old session for identical sources")) return false;
  // Cleanup test project before deleting its temporary fixture directory.
  document->createUntitled(temporary.path(), "Empty", &error);
  if (!check(viewport->sceneObjectCount() == 0, "clearing project releases every layer")) return false;
  // In the top view the blue cube covers half the red top face. Both
  // surfaces fall within one pick window, on opposite sides of its seam.
  auto overlap = unitTransforms;
  overlap[1].translation = {-5, 0, 0.5F};
  viewport->setSceneObjects(overlap, first);
  if (!check(waitUntil([&] { return viewport->meshRenderingAvailable(); }), "overlap mesh load")) return false;
  viewport->resetCamera();
  viewport->setAxisView(NavigationAxis::PositiveZ);
  waitUntil([&] { return false; }, 400);
  lockTools->setChecked(true);
  const QPointF seam(viewport->width() * 0.5, viewport->height() / 3.0);
  const QPointF onRed = seam + QPointF(3, 0);
  const QPointF onBlue = seam - QPointF(2, 0);
  if (!check(waitUntil([&] {
        const auto image = viewport->grabFramebuffer();
        const auto rear = image.pixelColor((onRed * viewport->devicePixelRatioF()).toPoint());
        const auto front = image.pixelColor((onBlue * viewport->devicePixelRatioF()).toPoint());
        return rear.red() > 2 * rear.blue() && front.blue() > 2 * front.red();
      }), "visible red pixel beside nearer blue mesh")) return false;
  const auto priorDistance = viewport->viewDistance();
  QMouseEvent nearEdge(QEvent::MouseButtonDblClick, onRed, viewport->mapToGlobal(onRed.toPoint()),
                       Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(viewport, &nearEdge);
  if (!check(std::abs(viewport->viewTarget().z() - 1.0F) < 0.02F &&
             viewport->viewDistance() == priorDistance && viewport->activeSceneId() == first,
             "locked double-click prefers the pixel under the cursor across layers")) return false;
  lockTools->setChecked(false);
  viewport->setSceneObjects({}, {});
  // Concurrent background loading of point/Gaussian layers must retain both
  // vertex buffers, including independent automatic shifts for large XYZ.
  QList<SceneObject> mixed;
  for (int kind = 0; kind < 2; ++kind) {
    QFile file(QDir(temporary.path()).filePath(QString("mixed-%1.ply").arg(kind)));
    if (!file.open(QIODevice::WriteOnly)) return false;
    QByteArray ply("ply\nformat ascii 1.0\nelement vertex 1681\nproperty double x\nproperty double y\nproperty double z\n");
    ply += kind == 0 ? "property uchar red\nproperty uchar green\nproperty uchar blue\n"
        : "property float f_dc_0\nproperty float f_dc_1\nproperty float f_dc_2\nproperty float opacity\nproperty float scale_0\nproperty float scale_1\nproperty float scale_2\nproperty float rot_0\nproperty float rot_1\nproperty float rot_2\nproperty float rot_3\n";
    ply += "end_header\n";
    for (int y = -20; y <= 20; ++y) {
      for (int x = -20; x <= 20; ++x) {
        ply += QString("%1 %2 1000000 %3\n")
            .arg(1'000'000.0 + (kind == 0 ? -3.0 : 3.0) + x * 0.05, 0, 'f', 3)
            .arg(1'000'000.0 + y * 0.05, 0, 'f', 3)
            .arg(kind == 0 ? "240 20 20" : "-1.5 -1.5 1.5 3 -3 -3 -3 1 0 0 0").toUtf8();
      }
    }
    file.write(ply);
    file.close();
    mixed.append({QString("mixed-%1").arg(kind), file.fileName(), {}, {}, {1, 1, 1}, 1681});
  }
  viewport->setSceneObjects(mixed, mixed[0].id);
  if (!check(waitUntil([&] { return viewport->selectableModelAvailable(); }), "mixed point load")) return false;
  viewport->setAxisView(NavigationAxis::PositiveZ);
  waitUntil([&] { return false; }, 400);
  QWheelEvent mixedZoom(center, viewport->mapToGlobal(center.toPoint()), {}, {0, -900},
                       Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
  QApplication::sendEvent(viewport, &mixedZoom);
  viewport->clearSelection();
  const bool mixedVisible = waitUntil([&] {
        frame = viewport->grabFramebuffer();
        return footprint(frame, true).count > 100 && footprint(frame, false).count > 100;
      });
  if (!capture.isEmpty()) frame.save(capture + ".mixed.png");
  if (!mixedVisible) {
    qInfo() << "MIXED DEBUG" << footprint(frame, true).count << footprint(frame, false).count
            << viewport->viewTarget() << viewport->viewDistance() << frame.size();
    viewport->activateSceneObject(mixed[1].id);
    qInfo() << "GAUSSIAN DEBUG" << viewport->scenePath() << viewport->gaussianRenderingAvailable()
            << viewport->selectableModelAvailable() << viewport->sceneCoordinates().localCenter()
            << viewport->viewTarget();
  }
  if (!check(mixedVisible, "concurrent large-coordinate point and Gaussian layers visible")) return false;
  const QPointF beforeSwitch = footprint(frame, false).center;
  if (!check(viewport->activateSceneObject(mixed[1].id) && viewport->gaussianRenderingAvailable(),
             "background Gaussian remains available")) return false;
  viewport->clearSelection();
  frame = viewport->grabFramebuffer();
  if (!check((footprint(frame, false).center - beforeSwitch).manhattanLength() < 3,
             "changing automatic coordinate shift does not move the image")) return false;
  lockTools->setChecked(true);
  for (bool pickRed : {true, false}) {
    // Refresh after recentering because both layers moved in screen space.
    frame = viewport->grabFramebuffer();
    const auto patch = footprint(frame, pickRed);
    if (!check(patch.count > 100, "point/Gaussian patch visible for navigation pick")) return false;
    const auto beforeActive = viewport->activeSceneId();
    const auto beforeIds = viewport->selectedSceneIds();
    const auto beforeData = document->sceneCollectionJson();
    if (!check(viewport->centerObservationAt(patch.center / viewport->devicePixelRatioF()) &&
               viewport->activeSceneId() == beforeActive && viewport->selectedSceneIds() == beforeIds &&
               document->sceneCollectionJson() == beforeData,
               "point/Gaussian double-click considers inactive layers without selecting or editing")) return false;
  }
  lockTools->setChecked(false);
  // The same actions drive the toolbar and menu. Verify both directions
  // of branch invalidation, then jump in the actual dock across layers.
  auto *history = window.findChild<QDockWidget *>("editHistoryDock");
  auto *steps = window.findChild<QListWidget *>("editHistoryList");
  if (!check(history && steps && !undo->isEnabled() && !redo->isEnabled(),
             "different sources do not inherit old commands")) return false;
  if (!history->isVisible()) history->toggleViewAction()->trigger();
  if (!check(waitUntil([&] { return steps->isVisible(); }) && steps->count() == 1,
             "open edit history at its initial state")) return false;
  const auto jump = [&](int row) {
    if (row < 0 || row >= steps->count()) return false;
    steps->scrollToItem(steps->item(row));
    const auto pos = steps->visualItemRect(steps->item(row)).center();
    if (steps->itemAt(pos) != steps->item(row)) return false;
    QMouseEvent down(QEvent::MouseButtonPress, pos, steps->viewport()->mapToGlobal(pos),
                     Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QMouseEvent up(QEvent::MouseButtonRelease, pos, steps->viewport()->mapToGlobal(pos),
                   Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(steps->viewport(), &down);
    QApplication::sendEvent(steps->viewport(), &up);
    return steps->currentRow() == row;
  };
  const auto moveX = [&] {
    viewport->selectModelForMove();
    key(Qt::Key_X); key(Qt::Key_2, "2"); key(Qt::Key_Return);
  };
  if (!check(viewport->activateSceneObject(mixed[0].id), "activate edited points")) return false;
  moveX();
  const auto moved = viewport->modelTranslation();
  if (!check(!close(moved, {}) && undo->isEnabled(), "commit move")) return false;
  undo->trigger();
  if (!check(close(viewport->modelTranslation(), {}) && redo->isEnabled(), "undo move via action")) return false;
  viewport->clearSelection();
  viewport->invertSelection();
  const auto count = viewport->renderedPointCount();
  viewport->deleteSelection();
  if (!check(count > 0 && !viewport->renderedPointCount() && !redo->isEnabled() &&
             steps->count() == 2 && steps->currentRow() == 1 &&
             undo->toolTip().contains(QFileInfo(mixed[0].path).fileName()),
             "delete after undo discards transform redo and describes the affected model")) return false;
  undo->trigger();
  if (!check(viewport->renderedPointCount() == count && redo->isEnabled(), "undo full deletion")) return false;
  viewport->clearSelection();
  moveX();
  if (!check(!redo->isEnabled() && steps->count() == 2 && close(viewport->modelTranslation(), moved),
             "move after undo discards deletion redo")) return false;
  if (!check(viewport->activateSceneObject(mixed[1].id), "activate Gaussian layer for history")) return false;
  viewport->selectModelForScale();
  key(Qt::Key_2, "2"); key(Qt::Key_Return);
  if (!check(close(viewport->modelScale(), {2,2,2}) && steps->count() == 3 &&
             jump(0) && close(viewport->modelScale(), {1,1,1}) && redo->isEnabled() &&
             viewport->activateSceneObject(mixed[0].id) && close(viewport->modelTranslation(), {}),
             "jump back across both original models")) return false;
  if (!check(jump(2) && close(viewport->modelTranslation(), moved) &&
             viewport->activateSceneObject(mixed[1].id) && close(viewport->modelScale(), {2,2,2}),
             "jump forward across both original models")) return false;
  const auto languageBefore = AppLanguage::current();
  const auto out = qEnvironmentVariable("GSW_EDIT_BOUNDS_EVIDENCE");
  QSet<QString> titles;
  for (const auto &language : AppLanguage::supported()) {
    AppLanguage::apply(language, false);
    titles.insert(history->windowTitle());
    if (!check(steps->currentRow() == 2 && close(viewport->modelScale(), {2,2,2}) &&
               undo->toolTip().contains(QFileInfo(mixed[1].path).fileName()) &&
               !redo->isEnabled(), "language changes preserve history position and target")) return false;
    if (!check(window.statusBar()->currentMessage() ==
                   QCoreApplication::translate("Workbench", "已回到第 %1 步，共 %2 步").arg(2).arg(2),
               "the visible jump confirmation follows the active language")) return false;
    if (!out.isEmpty() && !window.grab().save(QDir(out).filePath("history-" + language + ".png")))
      return false;
  }
  AppLanguage::apply(languageBefore, false);
  if (!check(titles.size() == 3, "history has three distinct localized titles")) return false;
  lockTools->setChecked(true);
  if (!check(!steps->isEnabled() && !undo->isEnabled() && !redo->isEnabled(),
             "editing lock protects history navigation")) return false;
  lockTools->setChecked(false);
  if (!check(jump(1) && close(viewport->modelScale(), {1,1,1}), "jump after unlock")) return false;
  redo->trigger();
  if (!check(steps->currentRow() == 2 && close(viewport->modelScale(), {2,2,2}),
             "redo after history navigation")) return false;
  history->toggleViewAction()->trigger();
  qInfo() << "EDIT_HISTORY_UI PASS: actions, original targets, branch cuts, jumps, languages, lock";
  viewport->setSceneObjects({}, {});
  qInfo() << "MULTI_SCENE PASS: append, same-frame rendering, Ctrl/Shift multiselection, shared-pivot group transforms, atomic cancel/undo/redo, unselected isolation, save/reopen, async replacement, mixed point/Gaussian layers with large XYZ";
  return true;
}

// The action rebuilds the retained collection, which verifies every remaining
// crop. Exercise a missing record after a successful open, then retry in place.
static bool checkRetainedCropOnUnload(const QStringList &sources, const QByteArray &ply) {
  QTemporaryDir temp;
  if (!temp.isValid() || sources.size() != 2) return false;
  const auto previous = qgetenv("GSW_UNTITLED_ROOT");
  const auto restoreRoot = qScopeGuard([&] {
    if (previous.isNull()) qunsetenv("GSW_UNTITLED_ROOT");
    else qputenv("GSW_UNTITLED_ROOT", previous);
  });
  const QDir root(temp.path());
  if (!root.mkpath("cache") || !root.mkpath("work") ||
      !qputenv("GSW_UNTITLED_ROOT", root.filePath("cache").toUtf8())) return false;
  const auto bytes = [](const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
  };
  const auto archive = root.filePath("layers.gsw");
  QBitArray mask(4);
  mask.setBit(1);
  QString error;
  WorkspaceDocument writer;
  if (!writer.createUntitled(root.filePath("work"), "layers", &error) ||
      !writer.addScenePath(sources.first(), &error)) return false;
  const QFileInfo source(writer.scenePath());
  const ScenePointEditSnapshot crop{writer.activeSceneId(), writer.scenePath(), mask,
                                    source.size(), source.lastModified().toMSecsSinceEpoch()};
  if (!writer.addScenePath(sources.last(), &error) ||
      !writer.saveWithScenePointEdits({crop}, [&] { return writer.save(archive, &error); }, &error))
    return false;
  const auto original = bytes(archive);
  MainWindow reader;
  auto *doc = reader.findChild<WorkspaceDocument *>();
  auto *action = reader.findChild<QAction *>("clearSceneAction");
  auto *console = reader.findChild<QPlainTextEdit *>("taskConsole");
  if (!doc || !action || !console || original.isEmpty() || !reader.openProjectFile(archive) ||
      !action->isEnabled() || doc->isModified()) return false;
  const auto layers = doc->sceneObjects();
  if (layers.size() != 2 || layers.first().savedDeletion != mask ||
      doc->activeSceneId() != layers.last().id) return false;
  const auto state = doc->sceneCollectionJson();
  const auto record = QDir(doc->rootPath()).filePath(pointEdits::relativeFile(layers.first().pointEditKey));
  const auto parked = record + ".held";
  const auto saved = bytes(record);
  const auto language = AppLanguage::current();
  const auto theme = QSettings().value("ui/theme");
  const auto lastSave = QSettings().value("project/lastSaveDirectory");
  const auto success = QCoreApplication::translate("Workbench", "已卸载 %1 个模型；原始文件保持不变。").arg(1);
  const auto retained = QDir::toNativeSeparators(layers.first().path);
  bool cancel = true;
  int confirmed = 0, errors = 0, unexpected = 0, changes = 0;
  QObject observer;
  QObject::connect(doc, &WorkspaceDocument::changed, &observer, [&] { ++changes; });
  QTimer answer;
  QObject::connect(&answer, &QTimer::timeout, &observer, [&] {
    auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
    if (!box || box->parentWidget() != &reader) return;
    if (box->button(QMessageBox::Yes) && box->button(QMessageBox::Cancel) &&
        box->informativeText() == QDir::toNativeSeparators(layers.last().path)) {
      ++confirmed;
      box->button(cancel ? QMessageBox::Cancel : QMessageBox::Yes)->click();
    } else {
      if (box->icon() == QMessageBox::Critical && box->text().contains(retained)) ++errors;
      else ++unexpected;
      box->reject();
    }
  });
  answer.start(10);
  action->trigger();
  if (confirmed != 1 || errors || unexpected || changes || doc->isModified() ||
      saved.isEmpty() || !QFile::rename(record, parked)) return false;
  cancel = false;
  action->trigger();
  const bool reported = console->toPlainText().contains(success);
  const bool unchanged = doc->sceneCollectionJson() == state && bytes(archive) == original &&
      bytes(parked) == saved && !QFile::exists(record) && bytes(layers.first().path) == ply &&
      bytes(layers.last().path) == ply && AppLanguage::current() == language &&
      QSettings().value("ui/theme") == theme && QSettings().value("project/lastSaveDirectory") == lastSave;
  const bool restored = QFile::rename(parked, record);
  qInfo() << "PROJECT_TREE_SELECTION retained crop" << "confirmed" << confirmed << "errors" << errors
          << "unexpected" << unexpected << "changes" << changes << "modified" << doc->isModified()
          << "successLog" << reported << "unchanged" << unchanged << "restored" << restored;
  if (confirmed != 2 || errors != 1 || unexpected || changes || doc->isModified() ||
      reported || !unchanged || !restored) return false;
  action->trigger();
  answer.stop();
  if (confirmed != 3 || errors != 1 || unexpected || changes != 1 || !doc->isModified() ||
      !console->toPlainText().contains(success) || doc->sceneObjects().size() != 1 ||
      doc->activeSceneId() != crop.id || doc->sceneObjects().first().savedDeletion != mask) return false;
  const auto copy = root.filePath("remaining.gsw");
  WorkspaceDocument reopened;
  return doc->save(copy, &error) && reopened.load(copy, &error) &&
      reopened.sceneObjects().size() == 1 && reopened.activeSceneId() == crop.id &&
      reopened.sceneObjects().first().savedDeletion == mask && bytes(reopened.scenePath()) == ply &&
      bytes(archive) == original && bytes(sources.first()) == ply && bytes(sources.last()) == ply;
}

bool runProjectTreeSelectionSmokeTest(MainWindow &window) {
  auto *tree = window.findChild<QTreeWidget *>(QStringLiteral("projectTree"));
  auto *viewport = qobject_cast<NativeViewport *>(window.centralWidget());
  auto *document = window.findChild<WorkspaceDocument *>();
  auto *unload = window.findChild<QAction *>(QStringLiteral("clearSceneAction"));
  QTemporaryDir directory;
  const auto check = [](bool ok, const char *message) {
    if (!ok) qCritical() << "PROJECT_TREE_SELECTION FAIL:" << message;
    return ok;
  };
  if (!check(tree && tree->isVisible() && viewport && document && unload && directory.isValid(),
             "real Project tree, workspace and unload action available")) return false;

  const QByteArray ply("ply\nformat ascii 1.0\nelement vertex 4\nproperty float x\n"
                       "property float y\nproperty float z\nend_header\n"
                       "0 0 0\n1 0 0\n0 1 0\n0 0 1\n");
  QString error;
  if (!check(document->createUntitled(directory.path(), QStringLiteral("Tree selection smoke"), &error),
             "isolated workspace opened")) return false;
  QStringList names;
  for (const QString &name : {QStringLiteral("tree-a.ply"), QStringLiteral("tree-b.ply")}) {
    QFile file(QDir(directory.path()).filePath(name));
    if (!check(file.open(QIODevice::WriteOnly) && file.write(ply) == ply.size(),
               "write owned point fixture")) return false;
    file.close();
    if (!check(document->addScenePath(file.fileName(), &error), "import owned point fixture")) return false;
    names.append(file.fileName());
  }
  const auto itemPoint = [tree](QTreeWidgetItem *item) {
    return tree->visualRect(tree->indexFromItem(item)).center();
  };
  const auto click = [tree](const QPoint &point, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    QMouseEvent down(QEvent::MouseButtonPress, point, tree->viewport()->mapToGlobal(point),
                     Qt::LeftButton, Qt::LeftButton, modifiers);
    QMouseEvent up(QEvent::MouseButtonRelease, point, tree->viewport()->mapToGlobal(point),
                   Qt::LeftButton, Qt::NoButton, modifiers);
    QApplication::sendEvent(tree->viewport(), &down);
    QApplication::sendEvent(tree->viewport(), &up);
  };
  const auto selectAll = [tree] {
    QKeyEvent event(QEvent::KeyPress, Qt::Key_A, Qt::ControlModifier, QStringLiteral("a"));
    QApplication::sendEvent(tree, &event);
  };

  tree->expandAll();
  QCoreApplication::processEvents();
  const auto rows = tree->findItems(QStringLiteral("tree-a.ply"), Qt::MatchExactly | Qt::MatchRecursive);
  const auto next = tree->findItems(QStringLiteral("tree-b.ply"), Qt::MatchExactly | Qt::MatchRecursive);
  if (!check(rows.size() == 1 && next.size() == 1 &&
             tree->itemAt(itemPoint(rows.first())) == rows.first() &&
             tree->itemAt(itemPoint(next.first())) == next.first(),
             "both model rows are actionable in the actual tree")) return false;
  click(itemPoint(rows.first()));
  click(itemPoint(next.first()), Qt::ShiftModifier);
  if (!check(tree->selectedItems().size() == 2 && viewport->selectedSceneIds().size() == 2,
             "Shift selects both models")) return false;
  click(itemPoint(next.first()), Qt::ControlModifier);
  if (!check(tree->selectedItems() == rows && viewport->selectedSceneIds().size() == 1,
             "Ctrl removes only the clicked model")) return false;
  selectAll();
  if (!check(tree->selectedItems().size() == 2 && viewport->selectedSceneIds().size() == 2 &&
             unload->isEnabled(), "Ctrl+A selects just the two models")) return false;

  bool confirmed = false;
  QTimer confirmation;
  confirmation.setSingleShot(true);
  QObject::connect(&confirmation, &QTimer::timeout, &window, [&] {
    if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        box && box->button(QMessageBox::Yes)) {
      confirmed = true;
      box->button(QMessageBox::Yes)->click();
    }
  });
  confirmation.start(0);
  unload->trigger();
  if (!check(confirmed && document->sceneObjects().isEmpty() && viewport->sceneObjectCount() == 0,
             "actual unload action removes the last two models")) return false;
  for (const auto &path : names) {
    QFile file(path);
    if (!check(file.open(QIODevice::ReadOnly) && file.readAll() == ply, "unload preserves source bytes"))
      return false;
  }

  tree->expandAll();
  QCoreApplication::processEvents();
  auto *root = tree->topLevelItem(0);
  if (!check(root && tree->itemAt(itemPoint(root)) == root, "empty project's root row can be clicked")) return false;
  click(itemPoint(root));
  qInfo() << "PROJECT_TREE_SELECTION selected rows after unloading and clicking:" << tree->selectedItems().size();
  const QString capture = qEnvironmentVariable("GSW_SMOKE_OUTPUT_DIR");
  if (!capture.isEmpty() &&
      !check(QDir().mkpath(capture) &&
                 tree->grab().save(QDir(capture).filePath(QStringLiteral("project-tree-after-unload.png"))),
             "record Project tree after unloading and clicking")) return false;
  if (!check(tree->selectedItems() == QList<QTreeWidgetItem *>{root} && viewport->selectedSceneIds().isEmpty(),
             "empty scene single-click selects only the clicked row")) return false;
  const QPoint blank(tree->viewport()->rect().center().x(), tree->viewport()->rect().bottom() - 2);
  if (!check(!tree->indexAt(blank).isValid(), "click point lies in real empty tree space")) return false;
  click(blank);
  if (!check(tree->selectedItems().isEmpty(), "empty-area click cancels selection")) return false;
  if (!capture.isEmpty() &&
      !check(tree->grab().save(QDir(capture).filePath(QStringLiteral("project-tree-deselected.png"))),
             "record Project tree after deselection")) return false;
  selectAll();
  if (!check(tree->selectedItems().isEmpty(), "Ctrl+A cannot select placeholders when no models exist"))
    return false;
  if (!check(checkRetainedCropOnUnload(names, ply),
             "unavailable retained crop rejects unload without dirtying, then restores and reopens")) return false;
  qInfo() << "PROJECT_TREE_SELECTION PASS: unloaded models, one selected row, blank-area deselection and model-only Ctrl+A";
  return true;
}
}
