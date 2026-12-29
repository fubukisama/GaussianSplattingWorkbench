// Relocation exercise using the real Qt File menu, a private temporary
// recovery base and offline synthetic assets. No rendering is required.
#include "AppLanguage.h"
#include "CameraPhotoIO.h"
#include "GlbImportRecord.h"
#include "ModelExport.h"
#include <QPushButton>
#include <QPlainTextEdit>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include "MainWindow.h"
#include "NativeViewport.h"
#include "WorkspaceDocument.h"
#include <QAction>
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDockWidget>
#include <QDialogButtonBox>
#include <QSettings>
#include <QTableWidget>
#include <QFileDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QTemporaryDir>
#include <QTimer>
#include <QStandardPaths>
#include <cstdio>
#include <cstdlib>

namespace {
void check(bool value,const char *name) {
  std::fprintf(stderr,"%s %s\n",value?"PASS":"FAIL",name);
  if (!value) std::exit(1);
}
QByteArray bytes(const QString &path) {
  QFile f(path);
  return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
QByteArray hash(const QByteArray &data) {
  return QCryptographicHash::hash(data,QCryptographicHash::Sha256).toHex();
}
void writeFile(const QString &path,const QByteArray &data) {
  QFile f(path);
  if(!QDir().mkpath(QFileInfo(path).dir().path()) || !f.open(QIODevice::WriteOnly|QIODevice::NewOnly) ||
      f.write(data)!=data.size()) std::exit(2);
}
void drain(int ms) {
  QEventLoop loop;
  QTimer::singleShot(ms,&loop,&QEventLoop::quit);
  loop.exec();
}
void choose(QAction *action,const QString &path) {
  check(action && action->isEnabled(),"File menu action is enabled");
  QTimer::singleShot(100,qApp,[path]{
    auto *dialog=qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
    check(dialog,"Qt file dialog");
    if(path.isEmpty()) return dialog->reject();
    if(dialog->fileMode()==QFileDialog::Directory) {
      dialog->setDirectory(path);
    } else {
      auto *edit=dialog->findChild<QLineEdit *>("fileNameEdit");
      check(edit,"filename field");
      edit->setFocus();
      edit->setText(path);
    }
    QTimer::singleShot(200,dialog,[dialog]{QMetaObject::invokeMethod(dialog,"accept");});
    QTimer::singleShot(4000,dialog,[dialog]{dialog->reject();});
  });
  action->trigger();
}

// A version can be readable while its working checkpoint cannot be published.
// Exercise the real Version History action in a disposable opened package.
void snapshotTransaction(gsw::MainWindow &window, gsw::WorkspaceDocument &doc,
                         gsw::NativeViewport &view, const QDir &root, QAction *saveAs, bool withCrop) {
  drain(100);
  const QString archive = doc.projectFilePath(), working = doc.workingManifestPath();
  const auto published = bytes(archive), checkpoint = bytes(working);
  const auto base = doc.sceneCollectionJson();
  const auto retained = doc.scenePath();
  const auto ply = bytes(retained);
  QString error;
  gsw::RecoveryStore store(root.filePath("second/cache"));
  const auto versions = store.projectSnapshots(doc.rootPath(), &error);
  auto *history = window.findChild<QAction *>("snapshotHistoryAction");
  check(history && history->isEnabled() && !versions.isEmpty() && !doc.isModified() &&
        !published.isEmpty() && !checkpoint.isEmpty() && !ply.isEmpty(), "saved version available");
  const auto selected = versions.first();
  const auto snapshot = bytes(selected.snapshotPath);
  const auto extra = root.filePath("input/unsaved.ply");
  const auto second = QByteArray(ply).replace("2 3 0","2 5 0");
  writeFile(extra, second);
  check(doc.addScenePath(extra, &error) && doc.setSceneTranslation({7,-2,4}, &error) &&
        doc.isModified() && doc.sceneObjects().size() == 2, "current unsaved layer and translation");
  drain(100);
  const auto current = doc.sceneCollectionJson();
  const auto cursor = view.editHistoryPosition();
  const auto edits = view.editHistory();
  const auto baseline = store.projectSnapshots(doc.rootPath(), &error);
  const auto savedDirectory = QSettings().value("project/lastSaveDirectory");
  int changes = 0, dirty = 0, grids = 0, prompts = 0, failures = 0;
  QObject observer;
  QObject::connect(&doc, &gsw::WorkspaceDocument::changed, &observer, [&] { ++changes; });
  QObject::connect(&doc, &gsw::WorkspaceDocument::modifiedChanged, &observer, [&] { ++dirty; });
  QObject::connect(&doc, &gsw::WorkspaceDocument::viewportGridSettingsChanged, &observer, [&] { ++grids; });
  const auto restore = [&](bool cancel) {
    const auto list = store.projectSnapshots(doc.rootPath(), &error);
    int index = -1;
    for (int i=0; i<list.size(); ++i)
      if (list[i].snapshotId == selected.snapshotId) index=i;
    check(index >= 0, "exact original snapshot still present");
    QTimer respond;
    QObject::connect(&respond, &QTimer::timeout, &observer, [&] {
      auto *modal = QApplication::activeModalWidget();
      if (!modal || modal->parentWidget() != &window) return;
      if (auto *box = qobject_cast<QMessageBox *>(modal)) {
        check(box->icon()==QMessageBox::Critical, "explicit restore failure");
        ++failures;
        box->reject();
        return;
      }
      auto *table = modal->findChild<QTableWidget *>("snapshotRecords");
      auto *buttons = modal->findChild<QDialogButtonBox *>();
      check(table && buttons && table->rowCount()==list.size(), "real version list");
      table->selectRow(index);
      for (auto *b : buttons->buttons()) {
        if (buttons->buttonRole(b) == (cancel ? QDialogButtonBox::RejectRole : QDialogButtonBox::AcceptRole)) {
          ++prompts;
          b->click();
          return;
        }
      }
    });
    respond.start(10);
    history->trigger();
    respond.stop();
    drain(50);
  };
  const auto intact = [&] {
    return doc.isModified() && doc.projectFilePath()==archive && doc.workingManifestPath()==working &&
           doc.sceneCollectionJson()==current && view.editHistoryPosition()==cursor && view.editHistory()==edits &&
           store.projectSnapshots(doc.rootPath(), &error).size()==baseline.size() &&
           !changes && !dirty && !grids && bytes(archive)==published && bytes(extra)==second &&
           bytes(selected.snapshotPath)==snapshot && QSettings().value("project/lastSaveDirectory")==savedDirectory;
  };
  // In the combined case, first try to unload the unsaved second layer.
  // The first layer must keep the exact saved deletion record.
  const auto session = doc.packageSession();
  const auto leaseHeld = [&] {
    QString why;
    return session && doc.ownsPackageSession(*session) && !store.lockPackageSession(*session, &why) &&
           why == QCoreApplication::translate("Workbench", "此恢复工作区正在另一个窗口中使用。");
  };
  const auto originalLayer = doc.sceneObjects().first();
  const auto record = QDir(doc.rootPath()).filePath(gsw::pointEdits::relativeFile(originalLayer.pointEditKey));
  const auto saved = withCrop ? bytes(record) : QByteArray{};
  const auto retainedCrop = [&] {
    return !doc.sceneObjects().isEmpty() && doc.sceneObjects().first().id == originalLayer.id &&
           doc.sceneObjects().first().savedDeletion == originalLayer.savedDeletion &&
           bytes(record) == saved && bytes(retained) == ply;
  };
  if (withCrop) {
    QBitArray expected(4);
    expected.setBit(1);
    auto *unload = window.findChild<QAction *>("clearSceneAction");
    auto *console = window.findChild<QPlainTextEdit *>("taskConsole");
    auto *move = window.findChild<QAction *>("moveModelAction");
    auto *undo = window.findChild<QAction *>("undoEditAction");
    check(unload && unload->isEnabled() && console && move && undo && leaseHeld() &&
          originalLayer.savedDeletion == expected && !saved.isEmpty() && doc.scenePath() == extra,
          "combined project has the retained crop, active second layer and exclusive lease");
    std::fprintf(stderr, "OBSERVED before_unload selectable=%d move=%d undo=%d cursor=%lld entries=%lld\n",
                 int(view.selectableModelAvailable()), int(move->isEnabled()), int(undo->isEnabled()),
                 (long long)cursor, (long long)edits.size());
    int confirmations = 0, errors = 0;
    QTimer answer;
    QObject::connect(&answer, &QTimer::timeout, &observer, [&] {
      auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
      if (!box || box->parentWidget() != &window) return;
      if (box->button(QMessageBox::Yes) && box->button(QMessageBox::Cancel) &&
          box->informativeText() == QDir::toNativeSeparators(extra)) {
        ++confirmations;
        box->button(QMessageBox::Yes)->click();
      } else {
        check(box->icon() == QMessageBox::Critical && box->text().contains(QDir::toNativeSeparators(retained)),
              "unload error identifies the retained layer");
        ++errors;
        box->reject();
      }
    });
    check(QFile::rename(record, record + ".held"), "park only the retained deletion record");
    answer.start(10);
    unload->trigger();
    answer.stop();
    drain(50);
    const auto success = QCoreApplication::translate("Workbench", "已卸载 %1 个模型；原始文件保持不变。").arg(1);
    const bool refused = confirmations == 1 && errors == 1 && !console->toPlainText().contains(success) &&
                         intact() && !QFile::exists(record) && bytes(record + ".held") == saved &&
                         bytes(working) == checkpoint;
    check(QFile::rename(record + ".held", record) && refused && retainedCrop() && leaseHeld(),
          "refused unload kept edits and lease, exact record restored");
  }
  restore(true);
  check(prompts==1 && !failures && intact() && bytes(working)==checkpoint, "cancel preserves unsaved work");
  check(QFile::rename(retained,retained+".held"), "temporarily unavailable retained working PLY");
  restore(false);
  check(QFile::rename(retained+".held",retained) && bytes(retained)==ply && prompts==2 && failures==1 &&
        intact() && bytes(working)==checkpoint, "missing dependency refuses restore without changing work");
  // Occupy the checkpoint name with an empty directory only in this temporary copy.
  check(QFile::rename(working,working+".held") && QDir().mkdir(working), "checkpoint path conflict");
  restore(false);
  const bool kept = intact();
  const bool files = bytes(archive)==published && bytes(working+".held")==checkpoint &&
      bytes(selected.snapshotPath)==snapshot && bytes(retained)==ply && bytes(extra)==second;
  std::fprintf(stderr, "OBSERVED checkpoint_conflict prompts=%d failures=%d changes=%d dirty_events=%d grid_events=%d modified=%d layers=%lld same_scene=%d cursor=%lld->%lld snapshots=%lld->%lld files=%d\n",
               prompts,failures,changes,dirty,grids,int(doc.isModified()),(long long)doc.sceneObjects().size(),
               int(doc.sceneCollectionJson()==current),(long long)cursor,(long long)view.editHistoryPosition(),
               (long long)baseline.size(),(long long)store.projectSnapshots(doc.rootPath(),&error).size(),int(files));
  check(QDir().rename(working,working+".empty") && QFile::rename(working+".held",working) &&
        bytes(working)==checkpoint, "exact working checkpoint restored");
  check(prompts==3 && failures==2 && kept && files, "failed checkpoint commit leaves live work intact");
  if (withCrop) check(retainedCrop() && leaseHeld(), "refused restore kept deletion record and lease");
  restore(false);
  check(prompts==4 && failures==2 && changes==1 && grids==1 && !dirty && doc.isModified() &&
        doc.sceneCollectionJson()==base && bytes(archive)==published && bytes(selected.snapshotPath)==snapshot &&
        QJsonDocument::fromJson(bytes(working)).object().value("sceneCollection")==base,
        "retry publishes the selected state once without changing the original package");
  if (withCrop) check(retainedCrop() && leaseHeld(), "successful retry kept deletion record and lease");
  const auto copy=root.filePath("second/recovered.gsw");
  choose(saveAs,copy);
  gsw::WorkspaceDocument reopened;
  check(doc.projectFilePath()==copy && reopened.load(copy,&error) && reopened.sceneObjects().size()==1 &&
        reopened.activeSceneId()==doc.activeSceneId() && reopened.sceneTranslation()==QVector3D{} &&
        bytes(reopened.scenePath())==ply && bytes(archive)==published && bytes(extra)==second,
        "Save As and reopen the recovered version with original inputs preserved");
  if (withCrop) {
    const auto layer = reopened.sceneObjects().first();
    check(layer.id == originalLayer.id && layer.savedDeletion == originalLayer.savedDeletion &&
          bytes(QDir(reopened.rootPath()).filePath(gsw::pointEdits::relativeFile(layer.pointEditKey))) == saved,
          "reopened copy contains the same cropped layer, mask and deletion bytes");
  }
}

// Attach a plain data set with recorded view and report hashes. Add one
// GLB per Gaussian representation and a two-point PTX station via the import chooser.
void roundTripAssets(gsw::MainWindow &window, gsw::WorkspaceDocument &doc, QDir root,
                     QAction *open, QAction *save, QAction *saveAs) {
  const auto assets=root.filePath("assets"), dataset=assets+"/capture";
  const auto image=QStringLiteral("input/wall.png"), report=QStringLiteral("source/initialization/reports/wall.json");
  const auto archived=QStringLiteral("source/initialization/inputs/wall.json");
  check(QDir().mkpath(dataset+"/input"),"synthetic data set directory");
  QImage photo(12,8,QImage::Format_RGB32);
  photo.fill(QColor(73,124,85));
  check(photo.save(dataset+'/'+image),"synthetic photograph");
  const auto pixels=bytes(dataset+'/'+image);
  const QByteArray result=R"({"feature":"wall","count":4})";
  const auto record=[](const QString &path,const QByteArray &data) {
    return QJsonObject{{"path",path},{"sha256",QString::fromLatin1(hash(data))}};
  };
  const QString identity=QString::fromLatin1(hash(pixels));
  const QJsonObject view{{"image_path",image},{"sha256",identity}};
  QJsonObject manifest{{"schema","gsw.camera_dataset/1"},{"views",QJsonArray{view}},{"data_identity",identity}};
  const auto prior=QJsonDocument(manifest).toJson();
  writeFile(dataset+'/'+report,result);
  writeFile(dataset+'/'+archived,prior);
  manifest["initialization_derivation"]=QJsonObject{{"schema","gsw.initialization_derivation/1"},
      {"input_manifest",record(archived,prior)},{"report_manifest",record(report,result)}};
  writeFile(dataset+"/camera_dataset.json",QJsonDocument(manifest).toJson());
  const QJsonObject info{{"version",1},{"schema","gsw.camera_dataset/1"},{"metadataPath","camera_dataset.json"},
                         {"posePolicy","locked"},{"dataIdentity",identity},{"blocked",false}};
  writeFile(dataset+"/camera_dataset_info.json",QJsonDocument(info).toJson());
  choose(window.findChild<QAction *>("attachDatasetAction"),dataset);
  check(doc.datasetPath()==dataset && doc.cameraDatasetIdentity()==identity,"attach data set with per-view hash");
  const auto appendModel=[&](const QString &path) {
    const auto before=doc.sceneObjects().size();
    QTimer timer;
    QObject::connect(&timer,&QTimer::timeout,[&]{
      auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
      if(!box) return;
      const bool ptx=path.endsWith(".ptx") && box->objectName()=="ptxFormatChoice";
      auto *button=box->findChild<QPushButton *>(ptx ? "ptxAcceptCyclone" : "appendSceneButton");
      check(button,ptx ? "confirm metres for the synthetic Cyclone station" : "choose Append for a new asset");
      button->click();
    });
    timer.start(50);
    choose(window.findChild<QAction *>("importSceneAction"),path);
    check(doc.sceneObjects().size()==before+1,"new working copy added to the existing project");
    return doc.sceneObjects().last();
  };
  QByteArray gaussian="ply\nformat ascii 1.0\nelement vertex 3\n";
  for(const auto *key:{"x","y","z","f_dc_0","f_dc_1","f_dc_2","opacity","scale_0","scale_1","scale_2","rot_0","rot_1","rot_2","rot_3"})
    gaussian+=QByteArray("property float ")+key+'\n';
  gaussian+="end_header\n";
  for(int i=0;i<3;++i)
    gaussian+=QByteArray::number(i)+" 1 0.25 0.3 -0.2 0.6 0.75 -2 -3 -4 1 0 0 0\n";
  gsw::ModelExportOptions options;
  options.sourcePath=assets+"/sample.ply";
  options.destinationPath=assets+"/sample.glb";
  options.format=gsw::ModelExportFormat::Glb;
  options.coordinates.unitDeclared=true;
  options.coordinates.unit=gsw::SceneLengthUnit::Metres;
  writeFile(options.sourcePath,gaussian);
  check(gsw::exportModelFile(options).success,"produce a small Gaussian GLB");
  const auto originalGlb=bytes(options.destinationPath);
  const auto glb=appendModel(options.destinationPath);
  const auto workingGlb=bytes(glb.path);
  options.sourcePath=assets+"/surfel.ply";
  options.destinationPath=assets+"/surfel.glb";
  gaussian.replace("property float scale_2\n","").replace(" -2 -3 -4 "," -2 -3 ");
  writeFile(options.sourcePath,gaussian);
  check(gsw::exportModelFile(options).success,"produce a 2DGS surfel GLB");
  const auto originalSurfel=bytes(options.destinationPath);
  const auto surfel=appendModel(options.destinationPath);
  const auto workingSurfel=bytes(surfel.path);
  const QByteArray station="2\n1\n0 0 0\n1 0 0\n0 1 0\n0 0 1\n"
      "1 0 0 0\n0 1 0 0\n0 0 1 0\n0 0 0 1\n1 2 3 .5\n2 3 4 .25\n";
  writeFile(assets+"/wall.ptx",station);
  const auto scan=appendModel(assets+"/wall.ptx");
  const auto workingScan=bytes(scan.path);
  check(workingGlb.startsWith("ply") && workingSurfel.startsWith("ply") && workingScan.startsWith("ply"),
        "three derived working copies are PLY");
  const auto output=root.filePath("second/assets.gsw"), relocated=root.filePath("first/again.gsw");
  const auto old=doc.projectFilePath();
  const auto oldHash=hash(bytes(old));
  choose(saveAs,output);
  check(doc.projectFilePath()==output && hash(bytes(old))==oldHash && QFile::copy(output,relocated),
        "new mixed project leaves previous save unchanged");
  check(root.rename("assets","assets-offline"),"linked photo, GLB and PTX moved offline");
  choose(open,relocated);
  const auto layers=doc.sceneObjects();
  check(doc.projectFilePath()==relocated && layers.size()==4 && layers[1].id==glb.id &&
        layers[2].id==surfel.id && layers[3].id==scan.id && bytes(layers[1].path)==workingGlb &&
        bytes(layers[2].path)==workingSurfel && bytes(layers[3].path)==workingScan,
        "working PLY bytes and layer IDs survive Save As and another move");
  const auto glbInfo=gsw::glbImport::layers(doc).value(glb.id).toObject();
  const auto surfelInfo=gsw::glbImport::layers(doc).value(surfel.id).toObject();
  check(glbInfo.value("sourceName")=="sample.glb" && glbInfo.value("originalEmbedded")==false &&
        glbInfo.value("sourceSha256").toString().toLatin1()==hash(originalGlb) &&
        surfelInfo.value("sourceName")=="surfel.glb" && surfelInfo.value("originalEmbedded")==false &&
        surfelInfo.value("sourceSha256").toString().toLatin1()==hash(originalSurfel) &&
        layers[3].textCloud["ptxSource"].toObject()["sourceSha256"].toString().toLatin1()==hash(station),
        "GLB and scan source hashes survive and the GLB stays external");
  const auto ds=doc.datasetPath();
  check(ds.startsWith(doc.rootPath()+'/') && bytes(ds+'/'+image)==pixels && bytes(ds+'/'+report)==result &&
        bytes(ds+'/'+archived)==prior && doc.cameraDatasetIdentity()==identity,
        "stored photograph and report chain resolve in the relocated working copy");
  const gsw::CameraPhotoReference ref{ds,image,identity};
  check(gsw::readCameraPhoto(ref,QSize(100,100)).status==gsw::CameraPhotoStatus::Available,
        "photo reader verifies the checked working-copy image");
  std::fprintf(stderr,"SHA256 photograph=%s report=%s glb=%s surfel_glb=%s ptx=%s\n",
               hash(pixels).constData(),hash(result).constData(),hash(originalGlb).constData(),
               hash(originalSurfel).constData(),hash(station).constData());
  const auto priorBytes=bytes(relocated), priorManifest=bytes(doc.workingManifestPath());
  const auto failedSave=[&] {
    bool stopped=false;
    QTimer timer;
    QObject::connect(&timer,&QTimer::timeout,[&] {
      if(auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget())){
        stopped=box->icon()==QMessageBox::Critical;
        box->accept();
      }
    });
    timer.start(80);
    save->trigger();
    check(stopped && bytes(relocated)==priorBytes && bytes(doc.workingManifestPath())==priorManifest &&
          doc.projectFilePath()==relocated,"failed Save keeps last package, active project and working manifest");
  };
  const auto held=root.filePath("held");
  check(QFile::rename(layers.first().path,held),"take managed PLY offline while a different same-name original exists");
  failedSave();
  check(QFile::rename(held,layers.first().path),"restore original working PLY");
  check(QFile::rename(ds+'/'+report,held),"temporarily remove synthetic report");
  writeFile(QFileInfo(relocated).dir().filePath("wall.json"),result);
  failedSave();
  check(QFile::rename(held,ds+'/'+report) && QFile::rename(ds+'/'+image,held),"restore report and take photo offline");
  check(gsw::verifyCameraPhotoLocation(ref).status==gsw::CameraPhotoStatus::Missing,"missing photo is unavailable");
  photo.fill(QColor(205,100,120));
  check(photo.save(ds+'/'+image) && gsw::verifyCameraPhotoLocation(ref).status==gsw::CameraPhotoStatus::Changed,
        "different same-name photo not accepted");
  failedSave();
  check(QFile::rename(ds+'/'+image,root.filePath("other.png")) && QFile::rename(held,ds+'/'+image),
        "restore the matching photograph");
  save->trigger();
  check(bytes(relocated)!=priorBytes && bytes(root.filePath("assets-offline/sample.glb"))==originalGlb &&
        bytes(root.filePath("assets-offline/wall.ptx"))==station && bytes(root.filePath("assets-offline/surfel.glb"))==originalSurfel &&
        bytes(root.filePath("assets-offline/capture/")+image)==pixels &&
        bytes(root.filePath("assets-offline/capture/")+report)==result && hash(bytes(old))==oldHash,
        "successful retry after restoration leaves original files unchanged");
}
} // namespace

int main(int argc,char **argv) {
  QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
  QApplication app(argc,argv);
  QStandardPaths::setTestModeEnabled(true);
  QCoreApplication::setOrganizationName("ProjectMoveTests");
  QCoreApplication::setApplicationName("ProjectMove");
  check(gsw::AppLanguage::initialize("zh_CN"),"native translations");
  QTemporaryDir temp;
  QDir root(temp.path());
  check(temp.isValid() && root.mkpath("work") && root.mkpath("first/cache") && root.mkpath("second/cache"),
        "two isolated recovery locations");
  const auto first=root.filePath("first/original.gsw"), moved=root.filePath("second/搬移.gsw");
  const auto copy=root.filePath("second/另存.gsw"), model=root.filePath("outside/wall.ply");
  const auto cameras=root.filePath("second/cameras.json");
  const QByteArray poses=R"([{"img_name":"other-survey","position":[4,5,6],"rotation":[[1,0,0],[0,1,0],[0,0,1]],"width":1200,"height":600}])";
  const QByteArray ply="ply\nformat ascii 1.0\nelement vertex 4\nproperty float x\nproperty float y\nproperty float z\n"
                       "end_header\n0 0 0\n2 0 0\n2 3 0\n0 3 0\n";
  const bool withCrop = app.arguments().contains("--workspace-sequence");
  writeFile(model,ply);
  qputenv("GSW_UNTITLED_ROOT",root.filePath("first/cache").toUtf8());
  {
    gsw::WorkspaceDocument doc;
    QString error;
    check(doc.createUntitled(root.filePath("work"),"Wall",&error) && doc.addScenePath(model,&error),
          "create project with an external point cloud");
    if (withCrop) {
      const QFileInfo source(model);
      QBitArray mask(4);
      mask.setBit(1);
      const gsw::ScenePointEditSnapshot crop{doc.activeSceneId(), doc.scenePath(), mask,
                                              source.size(), source.lastModified().toMSecsSinceEpoch()};
      check(doc.saveWithScenePointEdits({crop}, [&] { return doc.save(first, &error); }, &error),
            "original project saved with an explicit deletion record");
    } else {
      check(doc.save(first,&error),"original project saved with an external point cloud");
    }
    check(gsw::CameraTrajectory::loadForScene(doc.scenePath()).cameras().isEmpty(),"no cameras on the source workstation");
  }
  std::fprintf(stderr,"SHA256 original_ply=%s other_cameras=%s\n",hash(ply).constData(),hash(poses).constData());
  const auto original=hash(bytes(first));
  check(QFile::copy(first,moved) && root.rename("outside","offline") && hash(bytes(moved))==original,
        "copied project unchanged, source folder offline");
  writeFile(model,QByteArray(ply).replace("2 3 0","2 4 0"));
  writeFile(cameras,poses);
  qputenv("GSW_UNTITLED_ROOT",root.filePath("second/cache").toUtf8());
  gsw::MainWindow window;
  auto *doc=window.findChild<gsw::WorkspaceDocument *>();
  auto *view=window.findChild<gsw::NativeViewport *>();
  auto *photos=window.findChild<QListWidget *>("cameraPhotosList");
  auto *save=window.findChild<QAction *>("saveProjectAction");
  auto *saveAs=window.findChild<QAction *>("saveProjectAsAction");
  QAction *open=nullptr;
  for(auto *a:window.findChildren<QAction *>())
    if(a->shortcut()==QKeySequence::Open && a->text()=="打开工程")open=a;
  check(doc && view && photos && open && save && saveAs,"real Open, Save and Save As actions and photo list");
  int ready=0;
  QObject::connect(view,&gsw::NativeViewport::cameraTrajectoryChanged,[&]{++ready;});
  choose(open,moved);
  if (withCrop || app.arguments().contains("--snapshot-transaction")) {
    snapshotTransaction(window, *doc, *view, root, saveAs, withCrop);
    return 0;
  }
  auto *dock=window.findChild<QDockWidget *>("cameraPhotoDock");
  check(dock,"Camera Photos dock");
  dock->setFloating(true);
  dock->show();
  drain(900);
  check(dock->isVisible(),"Camera Photos dock open");
  check(doc->projectFilePath()==moved && bytes(doc->scenePath())==ply,"moved package retains original PLY despite replacement");
  check(ready>0,"viewport notified the camera panel");
  const auto working=doc->rootPath();
  check(gsw::AppLanguage::apply("en_US",false) && photos->accessibleName()=="Camera Photos" &&
        save->text()=="Save Project" && gsw::AppLanguage::apply("ja_JP",false) &&
        photos->accessibleName()=="カメラの写真" && save->text()=="プロジェクトを保存" &&
        gsw::AppLanguage::apply("zh_CN",false) && photos->accessibleName()=="相机照片" &&
        save->text()=="保存工程" && doc->rootPath()==working,"live language changes leave the same project open");
  const auto rows=photos->count();
  if(rows) std::fprintf(stderr,"OBSERVED list_name=%s\n",qPrintable(photos->item(0)->text()));
  const auto count=view->cameraCount();
  check(count==0 || view->cameraPhotoReference(0).relativePath.isEmpty(),
        "legacy pose alone does not authorize reading an image");
  const auto external=gsw::CameraTrajectory::loadForScene(doc->scenePath()).sourcePath()==cameras;
  std::fprintf(stderr,"OBSERVED camera_rows=%d poses=%lld notifications=%d from_other_survey=%d\n",
               rows,(long long)count,ready,int(external));
  choose(saveAs,{});
  check(doc->projectFilePath()==moved && doc->rootPath()==working && hash(bytes(moved))==original,
        "Save As cancellation preserves project and working root");
  choose(saveAs,copy);
  drain(300);
  check(doc->projectFilePath()==copy && doc->rootPath()!=working && hash(bytes(moved))==original &&
        hash(bytes(first))==original && bytes(doc->scenePath())==ply,"Save As creates a new project without changing inputs");
  const auto localFile=QFileInfo(doc->scenePath()).dir().filePath("cameras.json");
  const bool adopted=bytes(localFile)==poses;
  std::fprintf(stderr,"OBSERVED adopted_on_save_as=%d\n",int(adopted));
  save->trigger();
  drain(200);
  check(bytes(cameras)==poses && bytes(root.filePath("offline/wall.ply"))==ply,"external files unchanged after Save");
  check(QFile::rename(cameras,root.filePath("second/other-survey.json")),"unrelated survey moved away");
  choose(open,copy);
  drain(500);
  const bool retained=bytes(QFileInfo(doc->scenePath()).dir().filePath("cameras.json"))==poses;
  std::fprintf(stderr,"OBSERVED other_poses_in_reopened_package=%d camera_rows=%d\n",int(retained),photos->count());
  check(doc->projectFilePath()==copy && bytes(doc->scenePath())==ply && hash(bytes(first))==original &&
        hash(bytes(moved))==original && bytes(model)!=ply,"original packages and same-name alternative still separate");
  const bool isolated=!external && !adopted && !retained && rows==0 && count==0 && photos->count()==0;
  roundTripAssets(window,*doc,root,open,save,saveAs);
  check(isolated,"unrelated survey remains outside the camera list and package");
  return 0;
}
