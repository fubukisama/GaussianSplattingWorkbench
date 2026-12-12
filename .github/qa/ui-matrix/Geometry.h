// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Evidence.h"
#include "InitializationDialog.h"
#include "InitializationEditor.h"
#include "InitializationPreview.h"

namespace matrix {
inline void geometry(Evidence &e, MainWindow &w, QTemporaryDir &temp) {
  // Fixed synthetic public report: no worker, file import, depth estimation or
  // claim that these points came from a production reconstruction.
  InitializationDialog dialog("","",temp.path(),temp.path(),QString(64,'a'),{},QProcessEnvironment{},&w);
  dialog.resize(1080,730);
  dialog.show();
  auto *view=dialog.findChild<InitializationPreview *>();
  auto *editor=dialog.findChild<InitializationEditor *>();
  if(!e.check(view && editor && until([&]{return view->isVisible() && dialog.windowHandle()->isExposed();}),
              "embedded editor and preview visible"))return;
  const auto before=dialog.requestDocument();
  const auto init=editor->initialization();
  QJsonArray points,corners,cameras;
  for(int i=0;i<8;++i) corners.append(QJsonArray{i&1?2:-2,i&2?1:-1,i&4?2:0});
  for(int i=0;i<120;++i)points.append(QJsonArray{(i%15-7)*.25,(i/15-3.5)*.23,.1+(i%8)*.19});
  for(int i=0;i<2;++i)cameras.append(QJsonObject{
      {"view_id",i?"B":"A"},{"split",i?"val":"train"},{"width",800},{"height",600},
      {"K",QJsonArray{QJsonArray{600,0,400},QJsonArray{0,600,300},QJsonArray{0,0,1}}},
      {"c2w_opencv",QJsonArray{QJsonArray{1,0,0,i?1:-1},QJsonArray{0,1,0,0},
                               QJsonArray{0,0,1,-2},QJsonArray{0,0,0,1}}}});
  const QJsonObject report{{"preview",QJsonObject{{"frame","canonical"},{"display_origin",QJsonArray{0,0,0}},
                     {"points",points},{"bounds_corners",corners},{"views",cameras}}}};
  if(!e.check(view->setReport(report),"accept known camera and bounds report"))return;
  view->setSelectedView("A");
  QTest::qWait(100);
  e.picture(&dialog,"initialization");
  e.picture(view,"geometry-iso");
  const auto iso=view->grab().toImage();
  const QPoint center=view->rect().center();
  QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,center);
  const QPoint pos=center+QPoint(50,20);
  QMouseEvent move(QEvent::MouseMove,QPointF(pos),QPointF(view->mapToGlobal(pos)),
                   Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
  QApplication::sendEvent(view,&move);
  QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,pos);
  e.check(view->grab().toImage()!=iso,"initialization view rotates");
  view->setSelectedView("B");view->setProjection("xz");
  dialog.resize(680,600); QTest::qWait(120);
  e.picture(view,"geometry-xz");
  e.check(!dialog.isRunning() && init==editor->initialization() && before==dialog.requestDocument(),
          "preview selection, projection, resize keep initialization unchanged");
  QTest::keyClick(&dialog,Qt::Key_Escape);
  e.check(!dialog.isVisible(),"geometry cancelled");
}
} // namespace matrix
