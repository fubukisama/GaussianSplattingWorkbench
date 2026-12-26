// SPDX-FileCopyrightText: 2026 Gaussian Scene Workbench Contributors
// SPDX-License-Identifier: MIT
#include <QGuiApplication>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QSurfaceFormat>
#include <QDebug>

int main(int argc, char **argv) {
  const auto platform = qEnvironmentVariable("QT_QPA_PLATFORM");
  const auto mode = argc == 2 ? QByteArray(argv[1]) : QByteArray();
  if (platform == "xcb" && qEnvironmentVariableIsEmpty("DISPLAY")) {
    qCritical() << "Linux Qt prerequisite: xcb needs DISPLAY. Dependent tests will not run.";
    return 1;
  }
  QSurfaceFormat format;
  format.setVersion(3, 3);
  format.setProfile(QSurfaceFormat::CoreProfile);
  format.setDepthBufferSize(24);
  format.setStencilBufferSize(8);
  format.setSamples(4);
  if (mode != "widgets") QSurfaceFormat::setDefaultFormat(format);

  QGuiApplication app(argc, argv);
  qInfo() << "Linux Qt prerequisite:" << app.platformName() << mode;
  if (app.platformName() != platform || !app.primaryScreen()) {
    qCritical() << "Requested Qt platform or screen unavailable:" << platform;
    return 1;
  }
  if (mode == "widgets") return 0;

  QOpenGLContext context;
  context.setFormat(format);
  if (!context.create() || context.isOpenGLES() || context.format().version() < qMakePair(3, 3)) {
    qCritical() << "Desktop OpenGL 3.3 or newer required:" << context.format();
    return 1;
  }
  QOffscreenSurface surface;
  surface.setFormat(context.format());
  surface.create();
  if (!surface.isValid() || !context.makeCurrent(&surface)) {
    qCritical() << "Qt could not make the OpenGL context current";
    return 1;
  }
  auto *gl = context.functions();
  const auto *version = gl->glGetString(GL_VERSION);
  const auto *renderer = gl->glGetString(GL_RENDERER);
  qInfo() << "GL_VERSION" << reinterpret_cast<const char *>(version)
          << "GL_RENDERER" << reinterpret_cast<const char *>(renderer);
  context.doneCurrent();
  return version && renderer ? 0 : 1;
}
