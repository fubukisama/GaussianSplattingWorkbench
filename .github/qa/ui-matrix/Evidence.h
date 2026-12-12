// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "AppLanguage.h"
#include "AppTheme.h"
#include "MainWindow.h"
#include "SmokeTestSettings.h"
#include "UiSurfaceEvidence.h"
#include "WindowUi.h"
#include <QtWidgets>
#include <QtTest/QTest>
#include <QAccessible>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QTemporaryDir>
#include <functional>

namespace matrix {
using namespace gsw;

inline QByteArray bytes(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) return {};
  return file.readAll();
}
inline QString sha(const QByteArray &data) {
  return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}
inline bool writeNew(const QString &path, const QByteArray &data) {
  QFile file(path);
  return QDir().mkpath(QFileInfo(path).absolutePath()) &&
      file.open(QIODevice::WriteOnly | QIODevice::NewOnly) && file.write(data) == data.size() && file.flush();
}
inline bool until(const std::function<bool()> &ready, int ms = 5000) {
  QElapsedTimer timer;
  timer.start();
  while (!ready() && timer.elapsed() < ms) QTest::qWait(20);
  return ready();
}

// Widget grabs are Qt's live renderings, not photographs of the desktop. Keep
// these separate from the guarded QScreen evidence in Native UI Surfaces.
class Evidence final : public QObject {
public:
  explicit Evidence(QString directory) : root(std::move(directory)) {}
  QDir root;
  QJsonArray cases, images, errors;
  QString progressTag;
  QSet<QString> taken;
  bool check(bool ok, const QString &label) {
    cases.append(QJsonObject{{"id",label},{"pass",ok}});
    if (!ok) { errors.append(label); qCritical() << "MATRIX FAIL:" << label; }
    return ok;
  }
  bool picture(QWidget *w, const QString &name, bool fonts = true) {
    if (!check(w && w->isVisible() && w->width() > 0 && w->height() > 0 &&
               !taken.contains(name) && images.size() < 120, name + "/visible")) return false;
    const auto *vp = qobject_cast<NativeViewport *>(w);
    QImage img = vp ? static_cast<NativeViewport *>(w)->grabFramebuffer() : w->grab().toImage();
    if (!check(!img.isNull() && img.width()*qint64(img.height()) <= 16*1024*1024,
               name + "/frame")) return false;
    const auto first = img.pixel(0,0);
    bool ink = false;
    for (int y = 0; y < img.height() && !ink; y += 2)
      for (int x = 0; x < img.width(); x += 2)
        if (first != img.pixel(x,y)) { ink = true; break; }
    const auto path = root.filePath(name + ".png");
    if (!check(ink && !QFileInfo::exists(path) && img.save(path), name + "/nonblank")) return false;
    QJsonObject row{{"image",name + ".png"},{"sha256",sha(bytes(path))},
        {"mode",vp ? "live-viewport-framebuffer" : "live-widget-render"},
        {"locale",AppLanguage::current()},{"theme",AppTheme::currentTheme()==UiTheme::Light?"light":"dark"},
        {"dpr",w->devicePixelRatioF()},{"pixels",QJsonArray{img.width(),img.height()}},
        {"logical",QJsonArray{w->width(),w->height()}},{"windowExposed",w->window()->windowHandle() &&
            w->window()->windowHandle()->isExposed()}};
    if (fonts) row.insert("widgetFontFacts",uiSurfaceFontEvidence(w));
    images.append(row);
    taken.insert(name);
    return true;
  }
  bool eventFilter(QObject *target, QEvent *event) override {
    if (progressTag.isEmpty() || event->type()!=QEvent::Show) return false;
    auto *dialog = qobject_cast<QProgressDialog *>(target);
    if (!dialog) return false;
    const QString tag = progressTag=="exchange"
        ? (dialog->objectName()=="spzImportProgress"?"import-progress":"export-progress")
        : progressTag;
    if (taken.contains(tag)) return false;
    // The four original operations may finish before a compositor swap.
    // Record the actual visible transition without delaying their workers.
    if (dialog->isVisible()) picture(dialog, tag);
    if (!taken.contains(tag)) QTimer::singleShot(0,dialog,[this,dialog,tag] {
      if (dialog->isVisible() && !taken.contains(tag)) picture(dialog,tag);
    });
    return false;
  }
  bool finish() {
    const QJsonObject summary{{"schema","gsw.ui_matrix_slice/1"},
        {"source",qEnvironmentVariable("GSW_MATRIX_SOURCE")},{"driver",qEnvironmentVariable("GITHUB_SHA")},
        {"checks",cases},{"errors",errors},{"images",images},{"passed",errors.isEmpty() && !cases.isEmpty()}};
    return writeNew(root.filePath("result.json"),QJsonDocument(summary).toJson(QJsonDocument::Compact)) &&
           errors.isEmpty() && !cases.isEmpty();
  }
};

// The answer timer only services this process's modal dialogs. Never accept
// an unexpected prompt; do not use a global input or desktop automation API.
class Modal final {
  QTimer timer;
  QElapsedTimer clock;
public:
  Modal(Evidence &e, std::function<void(QDialog *)> drive) {
    clock.start();
    QObject::connect(&timer,&QTimer::timeout,&timer,[this,&e,drive]{
      auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
      if (!dialog || !dialog->isVisible()) return;
      if (clock.elapsed() > 30000) { e.check(false,"modal deadline"); dialog->reject(); return; }
      if (!qobject_cast<QProgressDialog *>(dialog)) drive(dialog);
    });
    timer.start(110);
  }
};
inline QAction *command(QWidget &root, const char *name, Evidence &e) {
  auto *a=root.findChild<QAction *>(QString::fromLatin1(name));
  if (!e.check(a && a->isEnabled(),QString::fromLatin1(name)+"/available")) return nullptr;
  return a;
}
inline void runAction(QWidget &root, const char *name, Evidence &e) {
  if (auto *a=command(root,name,e)) a->trigger();
}
} // namespace matrix
