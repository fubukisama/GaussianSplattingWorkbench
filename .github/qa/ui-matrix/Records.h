// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Evidence.h"
#include "ExternalBackupStore.h"
#include "RecoveryStore.h"
#include "UntitledWorkspaceStorage.h"

namespace matrix {
inline void histories(Evidence &e, MainWindow &w) {
  QTemporaryDir temp;
  auto *doc=w.findChild<WorkspaceDocument *>();
  const auto base=defaultUntitledWorkspaceBase();
  const QString project=temp.filePath("調査.gsw.json");
  if (!e.check(temp.isValid() && doc && doc->hasProject() && !base.isEmpty() &&
      QDir(base)==QDir(qEnvironmentVariable("GSW_UNTITLED_ROOT")) && doc->saveManifest(project),
      "isolated snapshots only")) return;
  RecoveryStore store(base);
  const auto bytesBefore=bytes(project);
  const QString data=temp.filePath("源データ");
  const QString archive=temp.filePath("backups");
  const QString restore=temp.filePath("restore");
  const QString source=temp.filePath("survey.gsw.json");
  const QByteArray witness="{\"revision\":1}";
  if (!e.check(writeNew(source,witness) && QDir().mkpath(restore),"prepare backup source")) return;
  // Real file count makes an observable restore possible; no slowed or mocked worker.
  for (int i=0;i<96;++i) {
    if(!e.check(writeNew(QDir(data).filePath(QString("record-%1.dat").arg(i)),QByteArray(8192,char(i))),
                "create owned data "+QString::number(i)))return;
  }
  ExternalBackupStore backups(archive);
  for (int i=0;i<2;++i) {
    // Identical project documents intentionally coalesce into one revision.
    auto revision=QJsonDocument::fromJson(bytesBefore).object();
    revision["name"]=QString("Survey %1").arg(i);
    if (!e.check(store.createProjectSnapshot(QJsonDocument(revision).toJson(),project,doc->rootPath(),20).has_value() &&
        backups.backupProject(source,data).has_value(),"create real history "+QString::number(i)))return;
  }
  QSettings().setValue("recovery/externalBackupRoot",archive);
  const auto showRecords=[&](const char *action,const QString &tableName,const QString &tag){
    bool seen=false;
    Modal inspect(e,[&](QDialog *dialog){
      auto *table=dialog->findChild<QTableWidget *>(tableName);
      if (!e.check(!seen && table && table->rowCount()>=2,tag+"/actual rows")){dialog->reject();return;}
      seen=true;
      table->setFocus();
      QTest::keyClick(table,Qt::Key_A,Qt::ControlModifier);
      e.check(table->selectionModel()->selectedRows().size()==table->rowCount(),tag+"/select all");
      e.picture(dialog,tag);
      QTest::keyClick(dialog,Qt::Key_Escape);
    });
    runAction(w,action,e);
    e.check(seen && bytes(project)==bytesBefore,tag+"/dismiss preserves project");
  };
  showRecords("snapshotHistoryAction","snapshotRecords","snapshots");
  showRecords("externalBackupsAction","backupRecords","backups");
  if (!e.check(backups.snapshots().size()==2 && bytes(source)==witness,"backup cancel kept sources"))return;
  bool chose=false, entered=false, submitted=false, completed=false, acceptedTarget=false;
  {
    Modal drive(e,[&](QDialog *dialog){
      if (auto *table=dialog->findChild<QTableWidget *>("backupRecords");table && !chose) {
        chose=true;
        table->selectRow(0);
        if (auto *buttons=dialog->findChild<QDialogButtonBox *>())
          for (auto *b:buttons->buttons()) if(buttons->buttonRole(b)==QDialogButtonBox::AcceptRole){
            b->click();return;
          }
      } else if (auto *file=qobject_cast<QFileDialog *>(dialog); file && !submitted) {
        // selectFile(existingDirectory) can navigate to its parent, which
        // previously made the test accept a different directory silently.
        // Use the visible editor, verify the public selection and require the
        // accepted signal to name exactly the test-owned restore directory.
        if(!entered){
          entered=true;
          file->setDirectory(temp.path());
          auto *edit=file->findChild<QLineEdit *>("fileNameEdit");
          if(!e.check(edit && edit->isVisible(),"restore directory input visible")){
            dialog->reject();return;
          }
          edit->setFocus();
          QTest::keyClick(edit,Qt::Key_A,Qt::ControlModifier);
          QTest::keyClicks(edit,"restore");
          return;
        }
        auto *box=file->findChild<QDialogButtonBox *>();
        auto *accept=box?box->button(QDialogButtonBox::Open):nullptr;
        if(!accept && box)for(auto *b:box->buttons())
          if(box->buttonRole(b)==QDialogButtonBox::AcceptRole)accept=qobject_cast<QPushButton *>(b);
        const auto selected=file->selectedFiles();
        if(!e.check(selected.size()==1 && QFileInfo(selected.first())==QFileInfo(restore) &&
           accept && accept->isEnabled() && accept->isVisible(),"restore destination actually selected")){
          e.picture(file,"unexpected-selection");dialog->reject();return;
        }
        QObject::connect(file,&QFileDialog::fileSelected,file,[&](const QString &destination){
          acceptedTarget=QFileInfo(destination)==QFileInfo(restore);
        });
        e.picture(file,"restore-selection");
        submitted=true;
        QTest::mouseClick(accept,Qt::LeftButton);
        return;
      } else if(auto *box=qobject_cast<QMessageBox *>(dialog);box && submitted) {
        completed=box->icon()==QMessageBox::Information;
        e.picture(box,"restore-result");
        box->accept();return;
      }
      e.check(false,"unexpected restore dialog");dialog->reject();
    });
    e.progressTag="restore-progress";
    runAction(w,"externalBackupsAction",e);
    e.progressTag.clear();
  }
  bool found=false;
  QDirIterator it(restore,QStringList{"record-70.dat"},QDir::Files,QDirIterator::Subdirectories);
  while (it.hasNext()) found|=bytes(it.next())==QByteArray(8192,char(70));
  e.check(chose && submitted && acceptedTarget,"chooser accepted the requested restore folder");
  e.check(completed,"restore completed");
  e.check(found,"restored payload matches under the chosen directory");
  e.check(bytes(source)==witness && bytes(project)==bytesBefore && backups.snapshots().size()==2,
          "original project and both backups remain intact");
}

inline void recovery(Evidence &e, MainWindow &w) {
  const auto base=defaultUntitledWorkspaceBase();
  if(!e.check(!base.isEmpty() && QDir(base)==QDir(qEnvironmentVariable("GSW_UNTITLED_ROOT")),
              "only owned recovery root"))return;
  RecoveryStore store(base);
  for(int i=0;i<6;++i) {
    auto record=store.beginWorkspace(QStringLiteral("復元 · 临时工程 %1").arg(i));
    if(!e.check(record.has_value() && writeNew(QDir(record->rootPath).filePath("sample.dat"),"own"),
                "create isolated record "+QString::number(i))) return;
  }
  int stage=0;
  QPointer<QTableWidget> table;
  QTimer questions;
  QObject::connect(&questions,&QTimer::timeout,&questions,[&] {
    auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
    if(!box) return;
    auto *cancel=box->button(QMessageBox::Cancel);
    auto *yes=box->button(QMessageBox::Yes);
    if(!e.check(yes && cancel && box->defaultButton()==cancel && table &&
                (stage==1 || stage==3),"batch cancellation is default")){box->reject();return;}
    const bool remove=stage==3;
    e.picture(box,remove?"confirm-batch":"cancel-batch");
    ++stage;
    (remove?yes:cancel)->click();
  });
  questions.start(90);
  Modal drive(e,[&](QDialog *dialog){
    if(qobject_cast<QMessageBox *>(dialog) || stage==1 || stage==3)return;
    table=dialog->findChild<QTableWidget *>("recoveryRecords");
    if(!e.check(table && table->isEnabled(),"recovery table present")){dialog->reject();return;}
    if(stage==0 || stage==2){
      table->setFocus();QTest::keyClick(table,Qt::Key_A,Qt::ControlModifier);
      if(!e.check(table->rowCount()==6 && table->selectionModel()->selectedRows().size()==6,
                  "only test-owned rows selected")){dialog->reject();return;}
      if(stage==0) e.picture(dialog,"recovery");
      ++stage;
      QTest::keyClick(table,Qt::Key_Delete);
    }else if(stage==4) {
      e.check(table->rowCount()==0,"confirmed removal clears only fixture list");
      ++stage; dialog->reject();
    }
  });
  e.progressTag="remove-progress";
  runAction(w,"recoveryCenterAction",e);
  e.progressTag.clear();
  e.check(stage==5 && store.recoverableWorkspaces().size()<=1,"confirmed removal completed");
}
} // namespace matrix
