// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Evidence.h"
#include "GenerationHistoryStore.h"
#include "RuntimeGuardDialog.h"
#include "TrainingOutputLocator.h"

namespace matrix {
// Metadata is enough to exercise the trust question. Nothing accepts trust,
// calls Python or deserializes a checkpoint. The opaque sentinel is not a model.
inline void resume(Evidence &e, MainWindow &window, const QString &backend) {
  auto *doc=window.findChild<WorkspaceDocument *>();
  auto *worker=window.findChild<ProcessSupervisor *>();
  if (!e.check(doc && worker && doc->hasProject(),"resume fixture project")) return;
  const QDir root(doc->rootPath());
  const auto dataset=root.filePath("datasets/sample");
  const auto config=root.filePath(".gsw/jobs/matrix.json");
  const auto output=root.filePath("output/matrix");
  const auto ready=output+"/.gsw-resume/ready.json";
  const auto token=QByteArray("Synthetic metadata-only witness; do not load.");
  const auto filename=QString("state-0123456789abcdef0123456789abcdef.pth");
  const auto file=output+"/.gsw-resume/"+filename;
  const QJsonObject cfg{{"nativeCheckpoint",true},{"backend",backend},{"projectRoot",root.absolutePath()},
      {"datasetPath",dataset},{"outputRoot",root.filePath("output")},{"outputScene","matrix"},
      {"outputDisplayName","matrix"},{"trainOptions",QJsonObject{{"iterations",10}}}};
  const QJsonObject guard{{"enabled",true},{"mode","pause"},{"usage_fraction",.89},
                          {"minimum_spare_mib",1024},{"max_consecutive_denials",3}};
  const QJsonObject meta{{"version",1},{"iteration",3},{"total",10},{"backend",backend},
       {"file",filename},{"sha256",sha(token)},{"identity",QString(64,'b')},
       {"runtime_options",QJsonObject{{"resourceGuard",guard}}}};
  const QString id="matrix-"+backend;
  const auto manifest=QJsonDocument(meta).toJson();
  const auto parameters=QJsonDocument(cfg).toJson();
  if (!e.check(QDir().mkpath(dataset) && writeNew(config,parameters) && writeNew(file,token) &&
       writeNew(ready,manifest) && saveActiveTrainingJob(root.path(),{config,output,true,id}) &&
       doc->setDatasetPath(dataset),"owned metadata accepted")) return;
  GenerationExperiment exp;
  exp.id=exp.resultSceneId=id; exp.pipeline="training"; exp.backend=backend; exp.displayName="matrix";
  exp.datasetPath=dataset; exp.outputRoot=output; exp.configurationPath=config;
  exp.status="paused"; exp.parameters=cfg;
  GenerationHistoryStore history(root.path());
  if (!e.check(history.upsert(exp) && history.resumeAvailability(id).available,"eligible metadata")) return;
  // Public, no-op presentation refresh. The recorded data stay attached.
  const QString locale=AppLanguage::current();
  AppLanguage::apply(locale=="en_US"?"ja_JP":"en_US",false);
  AppLanguage::apply(locale,false);
  QTest::qWait(150);
  int prompts=0,edits=0,launches=0;
  QObject witness;
  QObject::connect(worker,&ProcessSupervisor::taskLaunchRequested,&witness,[&]{++launches;});
  const auto initial=doc->sceneCollectionJson();
  Modal answer(e,[&](QDialog *dialog){
    if(auto *guardDialog=qobject_cast<RuntimeGuardDialog *>(dialog)){
      auto *spare=dialog->findChild<QSpinBox *>("resumeGuardMinimumSpareMiB");
      if(e.check(++edits<=2 && spare && spare->isEnabled() && spare->value()==1024 &&
                 guardDialog->configuration()==guard,"cancelled edit is not applied")){
        if(edits==1){
          QTest::keyClick(spare,Qt::Key_Up);
          e.check(spare->value()==1025,"real keyboard edits spare memory");
          e.picture(dialog,"guard-edited");
        } else e.picture(dialog,"guard-restored");
      }
      QTest::keyClick(dialog,Qt::Key_Escape);
      return;
    }
    auto *box=qobject_cast<QMessageBox *>(dialog);
    if(!e.check(box && box->button(QMessageBox::No) && box->defaultButton()==box->button(QMessageBox::No)
                 && ++prompts<=3,"trust defaults to No")) {dialog->reject();return;}
    if(prompts==1) e.picture(box,"trust");
    if(prompts<3) {
      for(auto *button:box->buttons()) if(box->buttonRole(button)==QMessageBox::ActionRole) {
        button->click(); return;
      }
      e.check(false,"guard action present");
    }
    box->button(QMessageBox::No)->click();
  });
  runAction(window,"resumeTrainingAction",e);
  e.check(prompts==3 && edits==2 && !worker->isRunning() && launches==0 &&
          doc->sceneCollectionJson()==initial && bytes(file)==token && bytes(ready)==manifest &&
          bytes(config)==parameters && history.resumeAvailability(id).available,
          "decline preserves metadata, source and project; no worker");
}
} // namespace matrix
