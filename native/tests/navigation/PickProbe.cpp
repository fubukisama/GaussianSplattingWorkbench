// Standalone synthetic Qt/OpenGL probe. It replaces main.cpp in a test build only.
#include "AppLanguage.h"
#include "NativeViewport.h"
#include "NavigationGizmo.h"
#include <QtTest/QTest>
#include <QtWidgets>
#include <QOpenGLFunctions>
#include <QOpenGLFunctions_3_3_Core>
#include <cmath>
#include <cstdlib>

namespace {
using namespace gsw;

void require(bool ok, const char *what) {
  if (!ok) {
    qCritical() << "FAIL" << what;
    std::exit(2);
  }
}

SceneObject cloud(const QDir &dir, bool foreground, double scale, double distance) {
  const auto name = foreground ? QStringLiteral("strip") : QStringLiteral("wall");
  const auto path = dir.filePath(name + ".ply");
  QByteArray rows;
  int count = 0;
  auto point = [&](double x, double y, double z, const char *rgb) {
    for (double value : {x, y, z}) rows += QByteArray::number(value * scale, 'g', 17) + " ";
    rows += rgb;
    ++count;
  };
  const double a = distance / (2.8 * std::sqrt(3.0));
  for (double x : {-a, a}) for (double y : {-a, a}) for (double z : {-a, a})
    point(x, y, z, "128 128 128\n");
  const double d = foreground ? 0.85 * distance : distance;
  const double step = 2 * d * std::tan(23.0 * std::acos(-1.0) / 180.0) / 640;
  if (foreground) {
    for (double v = 30; v < 51; v += 0.55) point(-125 * step, distance - d, v * step, "255 12 10\n");
  } else {
    for (double u = 95; u < 145; u += 0.65)
      for (double v = 25; v < 56; v += 0.65) point(-u * step, 0, v * step, "10 255 32\n");
  }
  QByteArray data = "ply\nformat ascii 1.0\ncomment unit ";
  data += scale == 100 ? "cm\n" : "m\n";
  data += "comment crs: synthetic\nelement vertex " + QByteArray::number(count) +
          "\nproperty double x\nproperty double y\nproperty double z\n"
          "property uchar red\nproperty uchar green\nproperty uchar blue\nend_header\n" + rows;
  QFile file(path);
  require(file.open(QIODevice::WriteOnly | QIODevice::NewOnly) && file.write(data) == data.size() && file.flush(),
          "write fixture");
  SceneObject object;
  object.id = name;
  object.path = path;
  object.vertexCount = count;
  return object;
}

QByteArray frameHash(const QImage &image) {
  return QCryptographicHash::hash(QByteArrayView(reinterpret_cast<const char *>(image.constBits()),
                                                 image.sizeInBytes()), QCryptographicHash::Sha256).toHex();
}
} // namespace

int main(int argc, char **argv) {
  QSurfaceFormat gl;
  gl.setVersion(3, 3);
  gl.setProfile(QSurfaceFormat::CoreProfile);
  gl.setDepthBufferSize(24);
  gl.setStencilBufferSize(8);
  gl.setSamples(4);
  QSurfaceFormat::setDefaultFormat(gl);
  QApplication app(argc, argv);
  QStandardPaths::setTestModeEnabled(true);
  app.setApplicationName("GswNavigationProbe");
  const auto args = app.arguments();
  require(args.size() == 3 && (args[1] == "m" || args[1] == "cm") &&
          (args[2] == "100" || args[2] == "0.125"), "usage: probe m|cm 100|0.125");
  const double scale = args[1] == "cm" ? 100.0 : 1.0;
  const double distance = args[2].toDouble();
  QTemporaryDir temp;
  require(temp.isValid() && AppLanguage::initialize("en_US"), "test root and locale");
  const QDir dir(temp.path());
  const QList<SceneObject> objects{cloud(dir, false, scale, distance), cloud(dir, true, scale, distance)};
  NativeViewport v;
  v.resize(1022, 640);
  v.show();
  require(QTest::qWaitForWindowExposed(&v) && v.isValid() && v.devicePixelRatioF() == 1, "DPR 1 OpenGL");
  v.makeCurrent();
  qInfo() << "renderer" << reinterpret_cast<const char *>(v.context()->functions()->glGetString(GL_RENDERER));
  v.doneCurrent();
  v.setSceneObjects(objects, objects.first().id);
  v.setEditToolsLocked(true);
  v.setInteractionMode(NativeViewport::InteractionMode::Inspect);
  for (const auto &o : objects) {
    require(v.activateSceneObject(o.id) && QTest::qWaitFor([&] {
      return QFileInfo(v.scenePath()) == QFileInfo(o.path) && v.selectableModelAvailable();
    }, 6000), "load layer");
  }
  require(v.activateSceneObject(objects.first().id) && v.visibleSceneObjectCount() == 2, "two layers");
  auto frame = [&] {
    v.resetCamera();
    v.setAxisView(NavigationAxis::PositiveY);
    QTest::qWait(420);
    const auto layout = navigationGizmoLayout(QMatrix4x4(), v.size(), QFontMetricsF(v.font()).height());
    QTest::mouseClick(v.windowHandle(), Qt::LeftButton, Qt::NoModifier, layout.projectionButton.center().toPoint());
    QTest::qWait(150);
    require(!v.orthographicProjection(), "perspective view");
  };
  frame();
  const auto before = v.grabFramebuffer();
  const QPoint cursor(630, 279);
  const auto green = before.pixelColor(cursor);
  const auto red = before.pixelColor(635, 279);
  const double eye = v.viewDistance();
  qInfo() << "scene" << v.size() << v.orthographicProjection() << eye << v.viewTarget() << green << red;
  require(!v.orthographicProjection() && std::abs(eye / scale - distance) < 0.0001, "perspective framing");
  // The one-pixel strip straddles a pixel boundary. At 4x MSAA the red and
  // green contributions can split evenly. Check its actual hit below as well.
  const bool halfCovered = std::abs(red.red() - 133) <= 2 && std::abs(red.green() - 134) <= 2 &&
                           std::abs(red.blue() - 21) <= 2;
  require(green.green() > 190 && green.red() < 70 &&
          ((red.red() > 190 && red.green() < 70) || halfCovered), "wall and strip");
  const auto selected = v.selectedSceneIds();
  const auto initial = v.viewTarget();
  auto doubleClick = [&](QPoint position) {
    QMouseEvent event(QEvent::MouseButtonDblClick, position, v.mapToGlobal(position),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&v, &event);
  };
  doubleClick(cursor);
  const auto target = v.viewTarget();
  require(target != initial && std::abs(target.y() / scale) < distance * 0.01 &&
          v.activeSceneId() == objects.first().id && v.viewDistance() == eye &&
          v.selectedSceneIds() == selected && !v.hasUnsavedSceneEdits(), "rear navigation pivot only");
  const auto centered = v.grabFramebuffer();
  doubleClick(QPoint(310, 250));
  require(v.viewTarget() == target, "empty pixel leaves pivot unchanged");
  frame();
  require(v.viewDistance() == eye && v.viewTarget() == initial, "repeat framing");
  // A caller can request clamped colour reads. Check a non-unit clip W and
  // require the navigation readback to leave the caller's state intact.
  v.makeCurrent();
  QOpenGLFunctions_3_3_Core desktopGl;
  require(desktopGl.initializeOpenGLFunctions(), "desktop GL for state check");
  GLint originalClamp = 0;
  desktopGl.glGetIntegerv(GL_CLAMP_READ_COLOR, &originalClamp);
  desktopGl.glClampColor(GL_CLAMP_READ_COLOR, GL_TRUE);
  doubleClick(QPoint(635, 279));
  GLint clamp = 0;
  desktopGl.glGetIntegerv(GL_CLAMP_READ_COLOR, &clamp);
  require(clamp == GL_TRUE, "colour read clamp preserved");
  desktopGl.glClampColor(GL_CLAMP_READ_COLOR, originalClamp);
  v.doneCurrent();
  require(std::abs(v.viewTarget().y() / scale - distance * 0.15) < distance * 0.01,
          "near strip is independently pickable");
  QJsonObject summary{{"stripYLocal", v.viewTarget().y()}, {"unit", args[1]}, {"rangeMetres", distance}, {"eyeLocal", eye},
                      {"targetLocal", QJsonArray{target.x(), target.y(), target.z()}},
                      {"planeYMillimetres", 1000.0 * target.y() / scale},
                      {"before", QString::fromLatin1(frameHash(before))},
                      {"centered", QString::fromLatin1(frameHash(centered))}};
  qInfo().noquote() << "PROBE" << QJsonDocument(summary).toJson(QJsonDocument::Compact);
}
