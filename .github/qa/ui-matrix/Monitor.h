// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Evidence.h"
#include "TrainingMonitorWidget.h"

namespace matrix {
inline void monitor(Evidence &e, MainWindow &window) {
  auto *tabs = window.findChild<QDockWidget *>("taskDock")->findChild<QTabWidget *>();
  auto *console = window.findChild<QPlainTextEdit *>("taskConsole");
  auto *panel = window.findChild<TrainingMonitorWidget *>();
  if (!e.check(tabs && console && panel,"task dock exists")) return;
  tabs->setCurrentWidget(panel);
  for (const QString &kind : {QString("3dgs"),QString("2dgs")}) {
    panel->beginTraining(QStringLiteral("坂道 · 模型 A / Trial with a long name — ")+QString(96,'M'),kind,200);
    for (int i=1;i<=18;++i) {
      WorkerStatus s;
      s.stage="train"; s.state="running"; s.iteration=i; s.totalIterations=200;
      s.gaussianCount=20000+i; s.loss=1./(i+1); s.psnr=15.+i*.4; s.elapsedSeconds=9.;
      s.trainingPerformance={{"version",1},{"backend",kind},{"iteration",i},{"wall_step_ms",50.}};
      panel->updateStatus(s);
    }
    auto *scroll=panel->findChild<QScrollArea *>("trainingMonitorScroll");
    auto *chart=panel->findChild<QWidget *>("trainingCurves");
    if (!e.check(scroll && chart,kind+"/components")) continue;
    QTest::qWait(130);
    e.picture(&window,kind+"-docked");
    e.check(panel->telemetry().samples().size()==18 && panel->telemetry().iteration()==18 &&
            panel->telemetry().gaussianCount()==20018,kind+"/telemetry");
    for(int i=0;i<7;++i) {
      auto *value=panel->findChild<QLabel *>("trainingMetricValue"+QString::number(i));
      e.check(value && value->isVisible() && !value->text().trimmed().isEmpty() && value->text()!="-",
              kind+"/metric-"+QString::number(i));
    }
    scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
    QTest::qWait(100);
    e.picture(chart,kind+"-curves");
    const auto pixels=chart->grab().toImage().convertToFormat(QImage::Format_RGB32);
    int loss=0,psnr=0;
    for (int y=pixels.height()/3;y<pixels.height();++y) {
      const auto *line=reinterpret_cast<const QRgb *>(pixels.constScanLine(y));
      for (int x=0;x<pixels.width();++x) {
        const auto c=line[x];
        loss+=qGreen(c)>qRed(c)+20 && qBlue(c)>qRed(c)+10;
        psnr+=qRed(c)>qGreen(c)+15 && qGreen(c)>qBlue(c)+16;
      }
    }
    e.check(loss>10 && psnr>10,kind+"/both-series-have-ink");
    scroll->verticalScrollBar()->setValue(0);
    panel->finishTraining(false,false,true);
    e.check(panel->telemetry().samples().size()==18,kind+"/pause-keeps-history");
  }
  tabs->setCurrentIndex(2);
  const QString marker=QStringLiteral("Open 坂道 / 旧模型 — point_cloud_02.ply");
  auto *worker=window.findChild<ProcessSupervisor *>();
  if (!e.check(worker && !worker->isRunning(),"no external worker")) return;
  emit worker->outputReady(marker+QString(210,'x')+"\n");
  QTest::qWait(100);
  const QString before=console->toPlainText();
  e.check(console->isReadOnly() && before.contains(marker),"raw mixed log preserved");
  e.picture(tabs,"log");
  auto *follow=command(window,"followLatestLogsAction",e);
  if (follow) { const bool old=follow->isChecked(); follow->trigger();
    e.check(old!=follow->isChecked() && before==console->toPlainText(),"follow toggle keeps text");
    follow->trigger(); }
}
} // namespace matrix
