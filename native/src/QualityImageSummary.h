#pragma once

#include "AppLanguage.h"

#include <QCoreApplication>
#include <QJsonObject>
#include <QLocale>

namespace gsw {
inline QString qualityImageSummary(const QString &split, const QJsonObject &counts, const QString &cameraCrop) {
  const auto text = [](const char *source) { return QCoreApplication::translate("Workbench", source); };
  const auto count = [&](const QString &key) { return QLocale().toString(counts.value(key).toInteger()); };
  const auto label = split == QStringLiteral("training_fit") ? AppLanguage::source("训练拟合（声明）")
      : split == QStringLiteral("held_out") ? AppLanguage::source("留出集（声明）") : AppLanguage::source("划分未验证");
  const auto pairing = cameraCrop == QStringLiteral("matched_declarations")
      ? AppLanguage::source("相机与裁剪声明一致") : AppLanguage::source("相机与裁剪未核验");
  return text(AppLanguage::source("%1 · 有效图像 %2 幅 · 有效像素 %3 · SSIM 窗口 %4 · %5"))
      .arg(text(label), count(QStringLiteral("views")), count(QStringLiteral("valid_pixels")),
           count(QStringLiteral("ssim_windows")), text(pairing));
}
} // namespace gsw
