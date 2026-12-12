// SPDX-License-Identifier: GPL-3.0-or-later
#include "Evidence.h"
#include "Geometry.h"
#include "Interactions.h"
#include "Launcher.h"
#include "Monitor.h"
#include "Records.h"
#include "Resume.h"
#include "StableRecovery.h"
#include <cstdio>

int workbenchSmokeMain(int argc,char *argv[]);

int main(int argc,char **argv){
  using namespace matrix;
  if(qgetenv("GITHUB_ACTIONS")!="true" || qgetenv("RUNNER_ENVIRONMENT")!="github-hosted" ||
      qgetenv("QT_QPA_PLATFORM")!="windows" || argc<2 || !QByteArray(argv[1]).startsWith("--smoke-test"))return 4;
  if(QByteArray(argv[1])!="--smoke-test-ui-matrix")return workbenchSmokeMain(argc,argv);
  if(argc!=5)return 4;
  const QString slice=QString::fromLatin1(argv[2]), lang=QString::fromLatin1(argv[3]), theme=QString::fromLatin1(argv[4]);
  const auto directory=qEnvironmentVariable("GSW_MATRIX_OUT");
  if(!QDir::isAbsolutePath(directory) || QFileInfo::exists(directory) || !QDir().mkpath(directory) ||
     !QRegularExpression("^[0-9a-f]{40}$").match(qEnvironmentVariable("GSW_MATRIX_SOURCE")).hasMatch() ||
     !QStringList{"zh_CN","ja_JP","en_US"}.contains(lang) || !QStringList{"light","dark"}.contains(theme))return 4;
  QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
  QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
  QSurfaceFormat fmt;fmt.setVersion(3,3);fmt.setProfile(QSurfaceFormat::CoreProfile);
  fmt.setDepthBufferSize(24);fmt.setStencilBufferSize(8);fmt.setSamples(4);fmt.setSwapInterval(1);
  QSurfaceFormat::setDefaultFormat(fmt);
  QApplication app(argc,argv);
  if(app.platformName()!="windows")return 4;
  app.setOrganizationName("GaussianSceneWorkbench");
  app.setApplicationName("Gaussian Scene Workbench");
  app.setApplicationVersion(GSW_VERSION);app.setQuitOnLastWindowClosed(false);
  app.setWindowIcon(QIcon(":/icons/gsw-app-icon.png"));
  QTemporaryDir temp;
  if(!temp.isValid())return 4;
  auto settings=isolateSmokeTestSettings(temp.filePath("settings"));
  if(!settings || !qputenv("GSW_UNTITLED_ROOT",temp.filePath("session").toUtf8()))return 4;
  app.setProperty("gswSmokeSettingsDirectory",settings->path());
  QSettings().setValue("updates/automaticCheck",false);
  if(slice=="recovery-layout"){
    Evidence report(directory);
    return recoveryLayout(report,temp)?0:2;
  }
  AppTheme::apply(app,100,false);
  AppTheme::applyThemeMode(app,theme=="dark"?UiThemeMode::Dark:UiThemeMode::Light,false);
  if(!AppLanguage::initialize(lang))return 4;
  AppTheme::apply(app,100,false);
  WindowUi::install();
  Evidence e(directory);
  app.installEventFilter(&e);
  MainWindow window;
  const QSize available=app.primaryScreen()->availableGeometry().size()-QSize(60,80);
  window.resize(QSize(1520,900).boundedTo(available));
  window.show();
  if(!e.check(until([&]{return window.windowHandle() && window.windowHandle()->isExposed() &&
      window.findChild<NativeViewport *>()->renderedFrameSerial()>0;},15000),"real OpenGL window")) {
    e.finish();return 2;
  }
  QTest::qWait(220);
  if(slice=="shell")shell(e,window);
  else if(slice=="launcher")launcher(e,temp);
  else if(slice=="training"){
    monitor(e,window);
    geometry(e,window,temp);
  }
  else if(slice=="resume-3dgs" || slice=="resume-2dgs")resume(e,window,slice.mid(7));
  else if(slice=="history")histories(e,window);
  else if(slice=="recovery")recovery(e,window);
  else if(slice=="gestures")gestures(e,window,temp);
  else if(slice=="narrow")gestures(e,window,temp,true);
  else if(slice=="exchange"){
    e.progressTag="exchange";
    e.check(runSpzSmokeTest(window),"real SPZ export/import/reopen and malformed input preserves edits");
    e.progressTag.clear();
    e.check(e.taken.contains("export-progress") && e.taken.contains("import-progress"),"two progress transitions");
  } else e.check(false,"unsupported slice");
  app.removeEventFilter(&e);
  return e.finish()?0:2;
}
