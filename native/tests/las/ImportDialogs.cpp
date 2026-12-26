// Standalone QtTest driver. Run only with the synthetic make_fixtures.py directory.
#include "AppLanguage.h"
#include "AppTheme.h"
#include "LasPointProcess.h"
#include "MainWindow.h"
#include "WindowUi.h"
#include <QtWidgets>
#include <QtTest/QSignalSpy>
#include <QtTest/QTest>
#include <QOpenGLFunctions>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace gsw;

void check(bool ok, const char *reason) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", reason);
    std::fflush(stderr);
    std::_Exit(2);
  }
}

QByteArray digest(const QString &path) {
  QFile file(path);
  QCryptographicHash hash(QCryptographicHash::Sha256);
  check(file.open(QIODevice::ReadOnly) && hash.addData(&file), "read file for SHA-256");
  return hash.result();
}

// Route the mouse through the top-level window, including hit testing and modality.
void click(QAbstractButton *button) {
  check(button && button->isVisible() && button->isEnabled(), "visible enabled button");
  auto *window = button->window();
  check(window == QApplication::activeModalWidget(), "button belongs to the active dialog");
  qInfo() << "Click" << button->text() << button->objectName() << window->windowTitle();
  const auto point = button->mapTo(window, button->rect().center());
  check(window->childAt(point) == button, "button at hit-test coordinates");
  check(!QApplication::activePopupWidget(), "no popup intercepting mouse input");
  QSignalSpy clicked(button, &QAbstractButton::clicked);
  QTest::mouseClick(window->windowHandle(), Qt::LeftButton, Qt::NoModifier,
                    button->mapTo(window, button->rect().center()));
  if (clicked.size() != 1) qInfo() << "Unexpected click count" << clicked.size() << "active" << QApplication::activeModalWidget();
  check(clicked.size() == 1, "one mouse click delivered");
}

enum class Outcome { Success, Cancel, Error };

struct Import : QObject {
  QPointer<QProgressDialog> progress;
  bool shown = false, hidden = false, cancelled = false;
  QElapsedTimer alert;
  const QJsonObject &catalog;
  explicit Import(const QJsonObject &translations) : catalog(translations) {}

  QString expected(const QString &source) const {
    const auto text = catalog[source].toObject()[AppLanguage::current()].toString();
    check(!text.isEmpty(), "translation in reference catalog");
    return text;
  }

  bool eventFilter(QObject *object, QEvent *event) override {
    if (event->type() != QEvent::Show && event->type() != QEvent::Hide) return false;
    if (auto *p = qobject_cast<QProgressDialog *>(object); p && p->objectName() == "lasPointImportProgress") {
      if (event->type() == QEvent::Hide) {
        hidden = true;
      } else {
        check(!hidden && !alert.isValid(), "progress reopened after dismissal or over an error");
        if (shown) return false; // XCB can deliver another Show while already visible.
        progress = p;
        shown = true;
        check(p->windowTitle() == expected("导入 LAS/LAZ 点云") &&
              p->labelText() == expected("正在保存测量数据并生成点云工作副本…"), "localized progress");
        connect(p, &QProgressDialog::canceled, this, [&]{ cancelled = true; });
        auto *bar = p->findChild<QProgressBar *>();
        check(bar, "progress indicator");
        connect(bar, &QProgressBar::valueChanged, this, [&]{ check(!cancelled, "update after cancellation"); });
      }
    } else if (auto *m = qobject_cast<QMessageBox *>(object);
               m && event->type() == QEvent::Show && m->icon() == QMessageBox::Critical) {
      check(!progress || !progress->isVisible(), "simultaneous progress and error");
      check(m->windowTitle() == expected("无法导入 LAS/LAZ 点云") &&
            m->text() == expected("LAS/LAZ 文件头、点记录或坐标无效，未完成操作。"), "localized parser error");
      if (!alert.isValid()) alert.start();
    }
    return false;
  }

  void run(QAction *action, const QString &path, Outcome outcome, bool append = true) {
    qInfo().noquote() << "Import" << QFileInfo(path).fileName();
    bool chosen = false, appended = false, acknowledged = false;
    QTimer poll;
    qApp->installEventFilter(this);
    QTimer::singleShot(15000, &poll, []{ check(false, "modal import did not return"); });
    connect(&poll, &QTimer::timeout, [&] {
      auto *w = QApplication::activeModalWidget();
      if (!w || !w->windowHandle() || !w->windowHandle()->isExposed()) return;
      if (auto *file = qobject_cast<QFileDialog *>(w); file && !chosen) {
        chosen = true;
        file->setDirectory(QFileInfo(path).absolutePath());
        auto *edit = file->findChild<QLineEdit *>("fileNameEdit");
        auto *buttons = file->findChild<QDialogButtonBox *>();
        check(edit && buttons, "file dialog controls");
        edit->setText(QFileInfo(path).fileName());
        click(buttons->button(QDialogButtonBox::Open));
      } else if (auto *box = qobject_cast<QMessageBox *>(w)) {
        if (auto *button = box->findChild<QPushButton *>("appendSceneButton")) {
          check(append && !appended, "unexpected append prompt");
          appended = true;
          click(button);
        } else {
          check(outcome == Outcome::Error && alert.isValid() && !acknowledged, "unexpected dialog");
          // Leave the alert open through several 60 ms progress ticks. No Esc or accept().
          if (alert.elapsed() < 300) return;
          click(box->button(QMessageBox::Ok));
          acknowledged = true;
        }
      } else if (w == progress && outcome == Outcome::Cancel && !cancelled) {
        click(progress->findChild<QPushButton *>());
      }
    });
    check(action && action->isEnabled(), "available File > Import Model action");
    poll.start(4);
    action->trigger();
    poll.stop();
    qApp->removeEventFilter(this);
    check(chosen && appended == append && shown && !progress && !QApplication::activeModalWidget(),
          "chooser, progress lifetime and modal stack");
    check(cancelled == (outcome == Outcome::Cancel) && acknowledged == (outcome == Outcome::Error) &&
          alert.isValid() == acknowledged, "expected cancellation or error confirmation");
  }
};
} // namespace

int main(int argc, char **argv) {
  if (argc == 3 && QByteArrayView(argv[1]) == "--internal-las-transaction") {
    QCoreApplication child(argc, argv);
    return gsw::lidar::workerMain(child.arguments()[2]);
  }
  QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
  QSurfaceFormat gl;
  gl.setVersion(3, 3);
  gl.setProfile(QSurfaceFormat::CoreProfile);
  gl.setDepthBufferSize(24);
  gl.setStencilBufferSize(8);
  gl.setSamples(4);
  QSurfaceFormat::setDefaultFormat(gl);
  QApplication app(argc, argv);
  app.setApplicationName("LasDialogsTest");
  app.setQuitOnLastWindowClosed(false);
  QStandardPaths::setTestModeEnabled(true);
  const auto args = app.arguments();
  check(args.size() == 4, "usage: probe synthetic-directory catalog.json locale");
  const QDir input(args[1]);
  QFile file(args[2]);
  check(file.open(QIODevice::ReadOnly), "reference catalog");
  const auto catalog = QJsonDocument::fromJson(file.readAll()).object();
  QTemporaryDir temp;
  QDir home(temp.path());
  check(temp.isValid() && home.mkdir("sessions") && home.mkdir("work"), "private workspace");
  qputenv("GSW_UNTITLED_ROOT", home.filePath("sessions").toUtf8());
  AppTheme::applyTheme(app, UiTheme::Dark, false);
  check(AppLanguage::initialize(args[3]) && AppLanguage::current() == args[3], "selected locale");
  AppTheme::apply(app, 100, false);
  WindowUi::install();
  MainWindow window;
  window.resize(1440, 900);
  window.show();
  auto *doc = window.findChild<WorkspaceDocument *>();
  auto *view = window.findChild<NativeViewport *>();
  auto *open = window.findChild<QAction *>("importSceneAction");
  QString error;
  check(doc && view && doc->createUntitled(home.filePath("work"), "Survey", &error), "new project");
  const auto seed = input.filePath("points-3.las"), retry = input.filePath("points-2.las");
  const auto cancel = input.filePath("cancel.las"), las = input.filePath("truncated.las"), laz = input.filePath("truncated.laz");
  QMap<QString, QByteArray> hashes;
  for (const auto &source : {seed, retry, cancel, las, laz}) hashes[source] = digest(source);
  const bool paged = qgetenv("GSW_FORCE_POINT_PAGING") == "1";
  auto ready = [&] {
    return QTest::qWaitFor([&] {
      return view->isValid() && view->exportableModelAvailable() && !doc->sceneObjects().isEmpty() &&
             QFileInfo(view->scenePath()) == QFileInfo(doc->sceneObjects().last().path) &&
             (paged ? (view->residentPointCount() > 0 && !view->hasEditableScene()) : view->hasEditableScene());
    }, 10000);
  };
  Import(catalog).run(open, seed, Outcome::Success, false);
  const auto project = home.filePath("original.gsw");
  check(ready() && doc->sceneObjects().size() == 1 && doc->save(project, &error) && ready(), "saved seed layer");
  view->makeCurrent();
  qInfo() << args[3] << (paged ? "paged" : "resident") << reinterpret_cast<const char *>(
      view->context()->functions()->glGetString(GL_RENDERER));
  view->doneCurrent();
  const auto original = doc->sceneObjects().first();
  const auto manifest = doc->workingManifestPath();
  for (const auto &path : {project, original.path, lidar::companion(original.path)}) hashes[path] = digest(path);
  const auto manifestHash = digest(manifest);
  const auto scene = doc->sceneCollectionJson();
  const auto stages = [&] { return QDir(doc->rootPath()).entryList({"las-points-*"}, QDir::Dirs); };
  const auto before = stages();
  const auto verifyFiles = [&] {
    for (auto it = hashes.cbegin(); it != hashes.cend(); ++it)
      check(digest(it.key()) == it.value(), "original files unchanged");
  };
  auto unchanged = [&](const QString &path, Outcome outcome) {
    Import(catalog).run(open, path, outcome);
    check(!doc->isModified() && doc->activeSceneId() == original.id && doc->sceneCollectionJson() == scene &&
          before == stages() && digest(manifest) == manifestHash && ready(), "scene, staging, manifest and viewport preserved");
    verifyFiles();
  };
  unchanged(las, Outcome::Error);
  unchanged(cancel, Outcome::Cancel);
  unchanged(las, Outcome::Error);
  unchanged(laz, Outcome::Error);
  Import(catalog).run(open, retry, Outcome::Success);
  const auto layers = doc->sceneObjects();
  check(layers.size() == 2 && layers.first().id == original.id && layers.last().id == doc->activeSceneId() &&
        layers.last().lasCloud["pointFormat"].toInt() == 2 && layers.last().vertexCount == 5 && ready(), "retry appends one valid layer");
  verifyFiles();
  qInfo() << "PASS direct error, cancel, LAS/LAZ error, retry, 3 OK clicks, original files unchanged";
}
