// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Evidence.h"
#include "NativeRecovery.h"

namespace matrix {
// Exercise the actual recovery window's native style, not the main application's
// QSS. No helper or install exists under this fresh temporary root.
inline bool recoveryLayout(Evidence &e, QTemporaryDir &temp) {
  using namespace gsw;
  if (!AppLanguage::initialize("zh_CN")) return false;
  NativeRecoveryWindow chooser(temp.filePath("not-an-installation"));
  chooser.show();
  if (!e.check(QTest::qWaitForWindowExposed(&chooser),"recovery window exposed")) return false;
  auto *langs=chooser.findChild<QComboBox *>("recoveryLanguage");
  auto *restore=chooser.findChild<QPushButton *>("recoveryRestore");
  if(!e.check(langs && restore,"recovery controls"))return false;
  for (const QString &locale: {QString("zh_CN"),QString("en_US"),QString("ja_JP")}) {
    langs->setCurrentIndex(langs->findData(locale));
    QTest::qWait(200);
    const auto stable=restore->geometry();
    QTest::qWait(120);
    e.check(AppLanguage::current()==locale && stable==restore->geometry() && !restore->isEnabled(),
            locale+"/no restore without helper and layout settled");
    for(auto *button:chooser.findChildren<QPushButton *>()) {
      if(button->isVisible())e.check(button->width()>=button->fontMetrics().horizontalAdvance(button->text()) &&
         chooser.rect().contains(QRect(button->mapTo(&chooser,QPoint()),button->size())),
         locale+"/readable/"+button->objectName());
    }
    e.picture(&chooser,"settled-"+locale);
  }
  chooser.close();
  return e.finish();
}
} // namespace matrix
