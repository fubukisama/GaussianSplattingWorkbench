# RC62 工程历史与保存失败保护 · 2026-12-27

[冻结源码 682e83863c9ed8a8ce1d01298c4417940a4faa44](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/682e83863c9ed8a8ce1d01298c4417940a4faa44)，树 `02cae5486e002bd246ff34acd2ecff1217a0d982`。**新增实跑 20/20 数据行，失败 0，跳过 0**。本分支只增加此报告，未改产品或仓库测试。旧版相机重开 5 行、Python 回归均未重跑或计入。

| Linux 无窗口入口 | 实际通过 | 覆盖 |
|---|---:|---|
| [GenerationHistoryStoreTests.cpp](../../native/tests/GenerationHistoryStoreTests.cpp) 原文件选测 | 18/18 | 11 个测试方法，包含 2DGS、3DGS 和四种网格阶段的状态判断，实验参数分离、重开、路径迁移、重复迁移、缺配置、结果改名、受保护结果回退及旧 PLY 字节保留 |
| 下附独立 CameraSave 探针 | 2/2 | 1 个方法，两种保存失败后从原包恢复相机数据 |

QtTest 两个进程原始汇总分别为 20 和 4 项通过，各扣除初始化与清理两项。环境为 Debian 13 x86-64，QtCore 与 QtTest 6.8.2。用 C++20、`-O0 -g0 -ffunction-sections -fdata-sections` 和链接器 `--gc-sections` 单独编译测试入口及所需 TrainingOutputLocator、WorkspaceDocument，复用已有 [GenerationHistoryStore](../../native/src/GenerationHistoryStore.cpp)、[PortableProject](../../native/src/PortableProject.cpp)、ScenePointEdits 对象及项目 ZIP 静态库。运行前后核对 25 个不同的仓库源码、测试和头文件路径，Git blob 均与冻结树一致。两个进程均采用 QTEST_GUILESS_MAIN，直接 Qt 动态依赖仅 Core 和 Test。未做完整构建或独立重建全部依赖。

## 保存失败的实际结果

- 托管 2DGS 数据集首次保存成功，第二次保存进度达到非零总量时取消。返回失败并给出错误，未发布新状态。
- 外链 3DGS 数据集连续成功保存两版，第三次仍传第一版修订号。在进度回调之前拒绝保存，第二版保留。这里检验版本冲突，没有模拟并发进程。
- 每行均在失败前后逐字节比对已有工程包、工作恢复清单、实验 JSON、相机清单、相机信息 JSON 和 PPM，共 12 次比对。随后移开临时工程和适用的外链数据目录，在新目录重开原包。成功恢复最后已发布修订号、数据集与实验相机路径、相机身份字段和锁定策略，清单及图像字节符合预期。重开后包本身未改变。

仅用临时合成数据。相机身份是固定测试值，检查字段保留，不认证真实校准或训练来源。未执行 Windows、桌面界面、GPU、实际训练、安装、发布或完整原生套件。未检验断电和真实用户数据。

## 复跑入口

使用对应无窗口测试可执行文件，选测参数如下。

```sh
./history experimentsRetainTheirIndependentParametersAfterReopening \
  fullStateResumeAvailabilityIsIndependentForEachNativeBackend \
  legacyPausedEntryMigratesWithoutStartingOrReplacingOtherExperiments \
  projectRelocationMovesManagedPathsButRetainsExternalInputs \
  meshStagesNeverAdvertisePreviewAsOptimizerStateResume \
  completedTrainingDoesNotOfferAnEarlierPausedCheckpoint \
  updatesKeepExperimentIdentityAndOriginalCreationTime \
  missingLegacyConfigurationDoesNotHideAnAlreadyArchivedExperiment \
  legacyMigrationPrefersItsProtectedPausedResult \
  changingAResultObjectDoesNotCreateASecondExperiment \
  migrationPrefersExperimentScopedCopiesAndPreservesLegacyCopies
./camera-save
```

<details>
<summary>独立探针 CameraSave.cpp，沿用仓库的微型相机夹具</summary>

以 UTF-8 和 LF 保存，源文件 SHA-256 为 `87ba84b0cdbf0d03c93cbd7357f0076f404799eb0979899d9c1f077188686b89`。用 Qt 6 moc 生成 CameraSave.moc，再与上述三个现有对象、项目 ZIP、Qt6Test 及 Qt6Core 链接。测试只在 QTemporaryDir 内操作。

```cpp
#include "GenerationHistoryStore.h"
#include "PortableProject.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QtTest>

using namespace gsw;

namespace {
bool writeJson(const QString &path, const QJsonObject &object) {
  QFile file(path);
  const auto bytes = QJsonDocument(object).toJson();
  return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

}
class CameraSave final : public QObject {
  Q_OBJECT
private slots:
  void preservesPublishedCamera_data() {
    QTest::addColumn<bool>("linked");
    QTest::addColumn<bool>("cancel");
    QTest::newRow("managed-2dgs-final-cancel") << false << true;
    QTest::newRow("external-3dgs-stale-revision") << true << false;
  }
  void preservesPublishedCamera() {
    QFETCH(bool,linked);
    QFETCH(bool,cancel);
    const QString backend = linked ? "3dgs" : "2dgs";
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    QDir base(temp.path());
    const auto root = base.filePath("source.files");
    const auto moved = base.filePath(QStringLiteral("移動 先.files"));
    const auto dataset = QDir(linked ? temp.path() : root).filePath(QStringLiteral("datasets/相机 撮影"));
    QVERIFY(QDir().mkpath(root));
    QVERIFY(QDir().mkpath(dataset));
    const auto metadata = QDir(dataset).filePath("camera_dataset.json");
    const QString identity(64, QLatin1Char('a'));
    const QJsonObject camera{{"metadataPath", metadata}, {"dataIdentity", identity}, {"posePolicy", "locked"}};
    const QJsonObject manifest{{"schema", "gsw.camera_dataset/1"}, {"data_identity", identity},
        {"pose_policy", "locked"}, {"views", QJsonArray{QJsonObject{{"image_path", "view.ppm"}}}}};
    QVERIFY(writeJson(metadata, manifest));
    QVERIFY(writeJson(QDir(dataset).filePath("camera_dataset_info.json"), camera));
    QFile image(QDir(dataset).filePath("view.ppm"));
    QVERIFY(image.open(QIODevice::WriteOnly));
    const QByteArray pixel("P6\n1 1\n255\nabc");
    QCOMPARE(image.write(pixel), pixel.size());
    image.close();

    GenerationExperiment value;
    value.id = "camera-history";
    value.backend = backend;
    value.pipeline = backend == "gs_depth" ? "mesh" : "training";
    value.displayName = backend;
    value.status = "completed";
    value.datasetPath = dataset;
    value.parameters = {{"projectRoot", root}, {"cameraDatasetPath", metadata},
                        {"cameraDatasetIdentity", identity}, {"posePolicy", "locked"}};
    QString error;
    QVERIFY2(GenerationHistoryStore(root).upsert(value, &error), qPrintable(error));
    const auto archive = QDir(root).filePath(".gsw/experiments/camera-history.json");
    auto read = [](const QString &path) {
      QFile file(path);
      return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };

    const auto file=base.filePath("record.gsw");
    QJsonObject state{{"schemaVersion",1},{"datasetPath",dataset},{"cameraDataset",camera}};
    QJsonObject initial,published,opened;
    QVERIFY2(portable::save(file,root,{},state,{},{},&initial,&error),qPrintable(error));
    const auto first=initial["packageRevision"].toString();
    QVERIFY(!first.isEmpty());
    published=initial;
    if(!cancel) {
      QVERIFY2(portable::save(file,root,{},state,first,{},&published,&error),qPrintable(error));
      QVERIFY(published["packageRevision"].toString()!=first);
    }
    const QStringList paths{file,portable::workingManifest(root),archive,metadata,
                             QDir(dataset).filePath("camera_dataset_info.json"),image.fileName()};
    QList<QByteArray> before;
    for(const auto &p : paths){before<<read(p); QVERIFY(!before.last().isEmpty());}
    bool atEnd=false,progressed=false;
    error.clear();
    QJsonObject attempted;
    const auto tick=[&](qint64 n,qint64 total){
      progressed=true;
      if(cancel && total>0 && n==total){atEnd=true;return false;}
      return true;
    };
    QVERIFY(!portable::save(file,root,{},state,first,{},&attempted,&error,tick));
    QVERIFY(!error.isEmpty());
    QCOMPARE(atEnd,cancel);
    QCOMPARE(progressed,cancel);
    QVERIFY(attempted.isEmpty());
    for(qsizetype i=0;i<paths.size();i++) QCOMPARE(read(paths[i]),before.at(i));
    QVERIFY(base.rename(root,base.filePath("offline.files")));
    if(linked) QVERIFY(base.rename(dataset,base.filePath("offline-dataset")));
    QVERIFY(base.mkpath(moved));
    error.clear();
    QVERIFY2(portable::open(file,moved,&opened,&error),qPrintable(error));
    QCOMPARE(opened["packageRevision"].toString(),published["packageRevision"].toString());
    const auto copy=GenerationHistoryStore(moved).record(value.id,&error);
    QVERIFY2(copy.isValid(),qPrintable(error));
    const auto dest=QDir(moved).filePath(opened["datasetPath"].toString());
    QCOMPARE(copy.datasetPath,dest);
    QCOMPARE(copy.backend,backend);
    QCOMPARE(copy.parameters["cameraDatasetIdentity"].toString(),identity);
    QCOMPARE(copy.parameters["posePolicy"].toString(),QStringLiteral("locked"));
    const auto path=copy.parameters["cameraDatasetPath"].toString();
    QCOMPARE(path,QDir(dest).filePath("camera_dataset.json"));
    QCOMPARE(path,QDir(moved).filePath(opened["cameraDataset"].toObject()["metadataPath"].toString()));
    QCOMPARE(read(path),QJsonDocument(manifest).toJson());
    QCOMPARE(read(QDir(dest).filePath("view.ppm")),pixel);
    QCOMPARE(read(file),before.at(0));
  }
};
QTEST_GUILESS_MAIN(CameraSave)
#include "CameraSave.moc"
```
</details>
