// Link in place of main.cpp, like PickProbe.cpp. Synthetic calibrated mesh only.
#include "AppLanguage.h"
#include "NativeViewport.h"
#include <QtTest/QTest>
#include <QtWidgets>
#include <QOpenGLFunctions>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace {
using namespace gsw;
void require(bool ok, const char *why) {
  if (!ok) {
    qCritical() << "FAIL" << why;
    std::exit(2);
  }
}

struct Lens {
  double fx, fy, skew, cx, cy;
};
constexpr Lens lenses[]{{520, 470, 23, 271.25, 219.75}, {982, 825, -13, 357.75, 257.25}};

void writeNew(const QString &path, const QByteArray &data) {
  QFile f(path);
  require(f.open(QIODevice::NewOnly | QIODevice::WriteOnly) &&
          f.write(data) == data.size() && f.flush(), "write fixture");
}

SceneObject panel(const QDir &dir) {
  // Plane Z = 100 + X / 5 + Y / 10. Position and full K follow the
  // hash-bound camera contract in CoordinateSceneSmokeTest.
  const QByteArray data =
      "ply\nformat ascii 1.0\nelement vertex 4\nproperty double x\nproperty double y\n"
      "property double z\nproperty uchar red\nproperty uchar green\nproperty uchar blue\n"
      "element face 2\nproperty list uchar int vertex_indices\nend_header\n"
      "-40 -30 89 10 255 32\n40 -30 105 10 255 32\n40 30 111 10 255 32\n"
      "-40 30 95 10 255 32\n3 0 2 1\n3 0 3 2\n";
  SceneObject object;
  object.id = "panel";
  object.vertexCount = 4;
  object.path = dir.filePath("panel.ply");
  writeNew(object.path, data);
  const QJsonArray pose{QJsonArray{1,0,0,0}, QJsonArray{0,1,0,0},
                        QJsonArray{0,0,1,0}, QJsonArray{0,0,0,1}};
  const QJsonObject identity{{"s", 1}, {"applied", true}, {"t", QJsonArray{0,0,0}},
      {"R", QJsonArray{QJsonArray{1,0,0}, QJsonArray{0,1,0}, QJsonArray{0,0,1}}}};
  QJsonArray views;
  for (const auto &k : lenses) {
    const QString name = QStringLiteral("view-%1").arg(views.size());
    views.append(QJsonObject{{"view_id", name}, {"image_path", name + ".png"},
        {"split", "train"}, {"projection_model", "PINHOLE"}, {"pixel_coordinates", "opencv_integer"},
        {"width", 640}, {"height", 480}, {"c2w_opencv", pose},
        {"K", QJsonArray{QJsonArray{k.fx,k.skew,k.cx}, QJsonArray{0,k.fy,k.cy}, QJsonArray{0,0,1}}}});
  }
  const auto sha = [](const QByteArray &bytes) {
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
  };
  const QJsonObject record{{"schema", "gsw.training_camera_contract/1"}, {"ply_sha256", sha(data)},
      {"input_data_identity", sha(data + QJsonDocument(views).toJson())}, {"views", views},
      {"scale", QJsonObject{{"status", "source_declared"}, {"source_unit", "m"},
          {"canonical_unit", "m"}, {"meters_per_unit", 1},
          {"evidence", QJsonArray{QJsonObject{{"kind", "source_declaration"},
                                             {"source", "synthetic-panel"}, {"unit", "m"}}}}}},
      {"transforms", QJsonObject{{"source_to_canonical", identity}, {"canonical_to_training", identity}}},
      {"clipping", QJsonObject{{"frame", "training"}, {"znear", .05}, {"backend_near", .1}, {"zfar", 350}}}};
  writeNew(dir.filePath("panel.camera-scale.json"), QJsonDocument(record).toJson());
  return object;
}

void inspect(NativeViewport &v, int index, bool strict) {
  const auto &k = lenses[index];
  v.resetCamera();
  require(v.setSourceCameraView(index) && !v.orthographicProjection(), "calibrated view");
  QTest::qWait(140);
  const auto image = v.grabFramebuffer();
  const auto dpr = v.devicePixelRatioF();
  const auto cursor = QPoint(v.width() / 2 + 47, v.height() / 2 - 23);
  const QPoint pixel = cursor * dpr;
  require(!image.isNull() && image.size() == v.size() * dpr, "physical size");
  const auto c = image.pixelColor(pixel);
  qInfo() << "FRAME" << index << image.size() << dpr << c << v.perspectiveFovDegrees()
          << QCryptographicHash::hash(QByteArrayView(reinterpret_cast<const char *>(image.constBits()),
                                                   image.sizeInBytes()), QCryptographicHash::Sha256).toHex();
  require(c.green() > c.red() + 30 && c.green() > c.blue() + 30, "panel visible at cursor");
  const auto initial = v.viewTarget();
  const auto eye = v.viewDistance();
  const auto selected = v.selectedSceneIds();
  QTest::mouseDClick(&v, Qt::LeftButton, Qt::NoModifier, cursor);
  require(v.viewTarget() != initial && v.viewDistance() == eye && v.selectedSceneIds() == selected &&
          !v.hasUnsavedSceneEdits() && !v.orthographicProjection(), "navigation only");
  // Intersect an independently constructed OpenCV ray with the analytical plane.
  const double ratio = std::min(image.width() / 640., image.height() / 480.);
  const double x = 320. + (pixel.x() + .5 - image.width() * .5) / ratio;
  const double y = 240. + (pixel.y() + .5 - image.height() * .5) / ratio;
  const double ry = (y - .5 - k.cy) / k.fy;
  const double rx = (x - .5 - k.cx - ry * k.skew) / k.fx;
  const double z = 100. / (1. - rx / 5. - ry / 10.);
  const auto target = v.sceneCoordinates().globalFromLocal(v.viewTarget());
  const auto error = std::hypot(target.x - z * rx, target.y - z * ry, target.z - z);
  qInfo().noquote() << "PANEL" << QJsonDocument(QJsonObject{{"lens", index}, {"dpr", dpr},
      {"size", QJsonArray{image.width(), image.height()}}, {"errorMM", 1000. * error},
      {"xyz", QJsonArray{target.x, target.y, target.z}}}).toJson(QJsonDocument::Compact);
  if (strict) require(error <= 8. * std::numeric_limits<float>::epsilon() * 100., "ray intersection");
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
  app.setApplicationName("GswLensProbe");
  QTemporaryDir temp;
  require(temp.isValid() && AppLanguage::initialize("en_US"), "temporary root and locale");
  const auto object = panel(QDir(temp.path()));
  const bool baseline = app.arguments().contains("--baseline");
  const bool reload = app.arguments().contains("--reload");
  int destroyed = 0;
  QPointer<QOpenGLContext> observed;
  for (int pass = 0; pass < 2; ++pass) {
    QWidget first, second;
    NativeViewport v(&first);
    const auto expose = [&](QWidget &window) {
      window.resize(848, 640);
      v.resize(848, 640);
      v.show();
      window.show();
      require(QTest::qWaitForWindowExposed(&window) && v.isValid() && v.context(), "OpenGL window");
      observed = v.context();
      QObject::connect(observed, &QOpenGLContext::aboutToBeDestroyed, [&]{ ++destroyed; });
    };
    expose(first);
    const auto loadPanel = [&] {
      v.setSceneObjects({object}, object.id);
      v.setEditToolsLocked(true);
      v.setInteractionMode(NativeViewport::InteractionMode::Inspect);
      require(QTest::qWaitFor([&]{return v.meshRenderingAvailable() && v.cameraCount() == 2 &&
              v.sceneCoordinates().provenance.value("native_hash_verified").toBool();}, 6000), "verified cameras");
      v.setRenderMode(NativeViewport::RenderMode::Mesh);
    };
    loadPanel();
    for (const QSize size : {QSize(848, 544), QSize(512, 640), QSize(848, 544)}) {
      v.resize(size);
      for (int lens : {0, 1}) inspect(v, lens, !baseline);
    }
    if (reload) {
      // Explicit close and reload. Transferring an already resident scene to
      // another top-level window is a separate lifecycle case (see RC30).
      v.setSceneObjects({}, {});
      QTest::qWait(200);
      v.setParent(&second);
      require(!observed, "old context released on reparent");
      expose(second);
      loadPanel();
      inspect(v, 0, !baseline);
    }
  }
  require(!observed && destroyed == (reload ? 4 : 2), "context teardown");
  qInfo() << (baseline ? "CONTROL contexts" : "PASS contexts") << destroyed;
}
