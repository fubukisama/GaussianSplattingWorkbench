#include "ModelExportDialog.h"
#include "AppLanguage.h"
#include <QComboBox>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QSettings>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QStandardItemModel>
#include <QVBoxLayout>

namespace gsw {
ModelExportDialog::ModelExportDialog(const ModelExportOptions &source, bool mesh, bool gaussian,
    const QStringList &protectedPaths, QWidget *parent, const QString &savedTextLayer)
    : QDialog(parent), mSource(source), mGaussian(gaussian), mProtectedPaths(protectedPaths) {
  mSource.recordedRepresentation=gaussian?QStringLiteral("gaussian"):mesh?QStringLiteral("mesh"):QStringLiteral("point_cloud");
  setObjectName(QStringLiteral("modelExportDialog"));
  AppLanguage::bind(this, "windowTitle", AppLanguage::source("导出模型"));
  setMinimumSize(320, 220);
  resize(700, 440);
  auto *layout = new QVBoxLayout(this);
  layout->setContentsMargins(16, 14, 16, 14);
  layout->setSpacing(12);
  auto *scroll = new QScrollArea(this);
  scroll->setObjectName(QStringLiteral("dialogBodyScroll"));
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  auto *body = new QWidget(scroll);
  body->setObjectName(QStringLiteral("dialogBody"));
  auto *bodyLayout = new QVBoxLayout(body);
  bodyLayout->setContentsMargins(0, 0, 0, 0);
  bodyLayout->setSpacing(12);
  scroll->setWidget(body);
  layout->addWidget(scroll, 1);
  auto *outer=bodyLayout;
  mScopePane=new QWidget(body);
  auto *scopeForm=new QFormLayout(mScopePane);scopeForm->setContentsMargins(0,0,0,0);
  scopeForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  scopeForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
  scopeForm->setFormAlignment(Qt::AlignLeft|Qt::AlignTop);
  mScope=new QComboBox(mScopePane);mScope->setObjectName(QStringLiteral("modelExportScope"));
  const auto scopeItem=[&](const char *id,const char *caption){
    // Both arguments must be unambiguous: ({}, QString) selects the
    // icon-and-caption overload and leaves Qt::UserRole empty.
    mScope->addItem(QString(),QVariant(QString::fromLatin1(id)));
    AppLanguage::bindComboItem(mScope,mScope->count()-1,caption);
  };
  scopeItem("current",AppLanguage::source("当前模型"));scopeItem("selected",AppLanguage::source("所选模型"));
  scopeItem("visible",AppLanguage::source("全部可见模型"));
  scopeForm->addRow(AppLanguage::text(new QLabel,AppLanguage::source("导出范围")),mScope);
  outer->addWidget(mScopePane);mScopePane->hide();
  mSinglePane=new QWidget(body);outer->addWidget(mSinglePane);
  bodyLayout=new QVBoxLayout(mSinglePane);bodyLayout->setContentsMargins(0,0,0,0);
  auto *intro = AppLanguage::text(new QLabel(this), AppLanguage::source("导出当前活动模型，不合并其他模型；使用完整源数据并应用裁剪结果，不受预览点数限制。"));
  intro->setWordWrap(true); bodyLayout->addWidget(intro);
  auto *name = new QLabel(QDir::toNativeSeparators(source.sourcePath), this);
  name->setTextFormat(Qt::PlainText); name->setWordWrap(true); bodyLayout->addWidget(name);
  auto *form = new QFormLayout;
  form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  form->setRowWrapPolicy(QFormLayout::WrapLongRows);
  form->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
  form->setHorizontalSpacing(14);
  form->setVerticalSpacing(9);
  bodyLayout->addLayout(form);
  mFormat = new QComboBox(this); mFormat->setObjectName(QStringLiteral("modelExportFormat"));
  const auto add = [&](ModelExportFormat format, const char *label) {
    mFormat->addItem({}, static_cast<int>(format));
    AppLanguage::bindComboItem(mFormat, mFormat->count() - 1, label);
  };
  add(ModelExportFormat::Ply, AppLanguage::source("PLY（保留源属性）"));
  if (gaussian) add(ModelExportFormat::Spz, AppLanguage::source("SPZ（压缩高斯）"));
  add(ModelExportFormat::Glb, gaussian ? AppLanguage::source("GLB（保留高斯外观）") : AppLanguage::source("GLB（glTF 2.0）"));
  add(ModelExportFormat::Xyz, AppLanguage::source("XYZ（坐标与颜色）"));
  add(ModelExportFormat::Csv, AppLanguage::source("CSV（坐标与颜色）"));
  if(!mesh&&!gaussian){
    add(ModelExportFormat::Las,AppLanguage::source("LAS（激光雷达点云）"));
    add(ModelExportFormat::Laz,AppLanguage::source("LAZ（无损压缩点云）"));
  }
  if (mesh) {
    add(ModelExportFormat::Obj, AppLanguage::source("OBJ（网格与贴图）"));
    add(ModelExportFormat::Stl, AppLanguage::source("STL（二进制三角网格）"));
  }
  form->addRow(AppLanguage::text(new QLabel(this), AppLanguage::source("文件格式")), mFormat);
  mCoordinates = new QComboBox(this); mCoordinates->setObjectName(QStringLiteral("modelExportCoordinates"));
  mCoordinates->addItem({}); mCoordinates->addItem({});
  AppLanguage::bindComboItem(mCoordinates, 0, AppLanguage::source("原始坐标（不应用模型变换）"));
  AppLanguage::bindComboItem(mCoordinates, 1, AppLanguage::source("场景坐标（应用位移、旋转、缩放）"));
  mRecovery = cameraScaleRecoveryCapability(source.sourcePath);
  const auto &recovery = mRecovery;
  if (recovery.preserve && recovery.currentFrame != QStringLiteral("training"))
    AppLanguage::bindComboItem(mCoordinates, 0, AppLanguage::source("当前文件坐标（保留尺度与来源记录）"));
  if (recovery.source) {
    if (gaussian && recovery.currentFrame == QStringLiteral("training"))
      AppLanguage::bindComboItem(mCoordinates, 0, AppLanguage::source("训练输出坐标（保留高斯原属性）"));
    mCoordinates->addItem(QString(), QVariant(QStringLiteral("source")));
    AppLanguage::bindComboItem(mCoordinates, mCoordinates->count() - 1, AppLanguage::source("恢复来源坐标与单位（另存 PLY）"));
    mCoordinates->addItem(QString(),QVariant(QStringLiteral("canonical")));
    AppLanguage::bindComboItem(mCoordinates,mCoordinates->count()-1,AppLanguage::source("恢复规范坐标（另存 PLY）"));
    mCoordinates->addItem(QString(),QVariant(QStringLiteral("training")));
    AppLanguage::bindComboItem(mCoordinates,mCoordinates->count()-1,AppLanguage::source("恢复训练坐标（另存 PLY）"));
    if (recovery.metric) {
      mCoordinates->addItem(QString(), QVariant(QStringLiteral("metric")));
      AppLanguage::bindComboItem(mCoordinates, mCoordinates->count() - 1, AppLanguage::source("恢复为米制规范坐标（另存 PLY）"));
    }
  }
  mCoordinates->setCurrentIndex(recovery.metric
      ? mCoordinates->findData(QStringLiteral("metric")) : recovery.preserve||gaussian ? 0 : 1);
  form->addRow(AppLanguage::text(new QLabel(this), AppLanguage::source("导出坐标")), mCoordinates);
  mBakeSceneTransform=new QCheckBox(this);mBakeSceneTransform->setObjectName(QStringLiteral("modelExportBakeSceneTransform"));
  AppLanguage::bind(mBakeSceneTransform,"text",AppLanguage::source("同时应用当前模型的场景变换"));
  AppLanguage::bind(mBakeSceneTransform,"toolTip",AppLanguage::source("先在当前文件框架应用位移、旋转与等比缩放，再恢复目标框架。镜像和非等比缩放会被拒绝；不会变换完整优化器检查点。"));
  mBakeSceneTransform->setChecked(source.applyTransform);form->addRow(QString(),mBakeSceneTransform);
  mOutputUnit = new QComboBox(this);
  mOutputUnit->setObjectName(QStringLiteral("modelExportOutputUnit"));
  mOutputUnit->addItem({},QString());
  AppLanguage::bindComboItem(mOutputUnit,0,AppLanguage::source("保留目标坐标单位"));
  for (const auto &unit : QStringList{QStringLiteral("m"),QStringLiteral("cm"),QStringLiteral("mm")})
    mOutputUnit->addItem(unit,unit);
  mOutputUnit->setCurrentIndex(recovery.metric?1:0);
  form->addRow(AppLanguage::text(new QLabel(this),AppLanguage::source("输出单位")),mOutputUnit);
  mCoordinateInfo = new QLabel(this);
  mCoordinateInfo->setObjectName(QStringLiteral("modelExportCoordinateInfo"));
  mCoordinateInfo->setWordWrap(true);
  bodyLayout->addWidget(mCoordinateInfo);
  mSpzOptions = new QWidget(this);
  mSpzOptions->setProperty("gswLayoutContainer", true);
  auto *spzForm = new QFormLayout(mSpzOptions);
  spzForm->setContentsMargins(0, 0, 0, 0);
  spzForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  spzForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
  spzForm->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
  spzForm->setHorizontalSpacing(14);
  spzForm->setVerticalSpacing(9);
  mSpzVersion = new QComboBox(mSpzOptions); mSpzVersion->setObjectName(QStringLiteral("spzVersion"));
  mSpzVersion->addItem(QStringLiteral("SPZ v4 (Zstandard)"), 4);
  mSpzVersion->addItem(QStringLiteral("SPZ v3 (gzip)"), 3);
  const int versionIndex = mSpzVersion->findData(source.spzVersion);
  mSpzVersion->setCurrentIndex(versionIndex < 0 ? 0 : versionIndex);
  spzForm->addRow(AppLanguage::text(new QLabel(this), AppLanguage::source("SPZ 版本")), mSpzVersion);
  mSpzQuality = new QComboBox(mSpzOptions); mSpzQuality->setObjectName(QStringLiteral("spzQuality"));
  for (const char *key : {AppLanguage::source("紧凑（较小文件）"), AppLanguage::source("均衡（推荐）"), AppLanguage::source("高精度（较大文件）")}) {
    mSpzQuality->addItem({}); AppLanguage::bindComboItem(mSpzQuality, mSpzQuality->count() - 1, key);
  }
  mSpzQuality->setCurrentIndex(source.spzQuality >= 0 && source.spzQuality <= 2 ? source.spzQuality : 1);
  spzForm->addRow(AppLanguage::text(new QLabel(this), AppLanguage::source("压缩质量")), mSpzQuality);
  mSpzShDegree = new QComboBox(mSpzOptions); mSpzShDegree->setObjectName(QStringLiteral("spzShDegree"));
  mSpzShDegree->addItem({}, -1);
  AppLanguage::bindComboItem(mSpzShDegree, 0, AppLanguage::source("保留源球谐阶数"));
  for (int degree = 0; degree <= 4; ++degree) mSpzShDegree->addItem(QString::number(degree), degree);
  const int degreeIndex = mSpzShDegree->findData(source.spzMaximumShDegree);
  mSpzShDegree->setCurrentIndex(degreeIndex < 0 ? 0 : degreeIndex);
  spzForm->addRow(AppLanguage::text(new QLabel(this), AppLanguage::source("最大球谐阶数")), mSpzShDegree);
  bodyLayout->addWidget(mSpzOptions);
  auto *pathLayout = new QHBoxLayout;
  mPath = new QLineEdit(QFileInfo(source.sourcePath).dir().filePath(
      QFileInfo(source.sourcePath).completeBaseName() + QStringLiteral("-exported.ply")), this);
  mPath->setObjectName(QStringLiteral("modelExportPath"));
  auto *browse = AppLanguage::text(new QPushButton(this), AppLanguage::source("选择位置..."));
  pathLayout->addWidget(mPath, 1); pathLayout->addWidget(browse);
  form->addRow(AppLanguage::text(new QLabel(this), AppLanguage::source("输出文件")), pathLayout);
  mDescription = new QLabel(this); mDescription->setWordWrap(true);
  mDescription->setObjectName(QStringLiteral("modelExportDescription"));
  bodyLayout->addWidget(mDescription);
  if (!savedTextLayer.isEmpty() && !mesh && !gaussian && source.coordinates.unitDeclared &&
      source.coordinates.unit != SceneLengthUnit::Unknown && !source.coordinates.hasUnitConflict()) {
    mSavedTextLayer = new QWidget(mSinglePane);
    auto *panel = new QVBoxLayout(mSavedTextLayer);
    panel->setContentsMargins(0, 0, 0, 0);
    auto *hint = AppLanguage::text(new QLabel, AppLanguage::source("要保留原始属性和有效标志，请复制下方标识，关闭此窗口后在源码根目录单独运行命令。将 KEY 换为标识，指定相应工程和新 CSV 文件名。命令使用源坐标和已保存的删点记录。此处的“导出”仍只写坐标和显示色。"));
    hint->setWordWrap(true);
    panel->addWidget(hint);
    auto *example = new QLabel(QString::fromLatin1(
        "python scripts/export_text_point_attributes.py \"FILE.gsw\" --saved-layer KEY --output \"NEW.csv\""));
    example->setTextFormat(Qt::PlainText);
    example->setWordWrap(true);
    example->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    panel->addWidget(example);
    auto *row = new QHBoxLayout;
    auto *reference = new QLineEdit(savedTextLayer);
    reference->setObjectName(QStringLiteral("savedTextLayerReference"));
    reference->setReadOnly(true);
    reference->setCursorPosition(0);
    AppLanguage::bind(reference, "accessibleName", AppLanguage::source("已保存的工程版本和图层 ID"));
    row->addWidget(reference, 1);
    auto *copy = AppLanguage::text(new QPushButton, AppLanguage::source("复制图层标识"));
    // Keep Return on the copy action, away from the ordinary export button.
    reference->setFocusProxy(copy);
    copy->setAutoDefault(true);
    connect(copy, &QPushButton::clicked, reference, [reference] {
      reference->selectAll();
      reference->copy();
    });
    row->addWidget(copy);
    panel->addLayout(row);
    bodyLayout->addWidget(mSavedTextLayer);
  }
  mCollectionPane=new QWidget(body);outer->addWidget(mCollectionPane);
  auto *collection=new QVBoxLayout(mCollectionPane);collection->setContentsMargins(0,0,0,0);
  mCollectionDescription=new QLabel;mCollectionDescription->setObjectName(QStringLiteral("modelCollectionDescription"));
  mCollectionDescription->setWordWrap(true);collection->addWidget(mCollectionDescription);
  mCollectionCount=new QLabel;mCollectionCount->setObjectName(QStringLiteral("modelCollectionCount"));collection->addWidget(mCollectionCount);
  mCollectionNames=new QListWidget;mCollectionNames->setObjectName(QStringLiteral("modelCollectionNames"));
  mCollectionNames->setSelectionMode(QAbstractItemView::NoSelection);collection->addWidget(mCollectionNames);
  auto *batchForm=new QFormLayout;
  batchForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  batchForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
  batchForm->setFormAlignment(Qt::AlignLeft|Qt::AlignTop);collection->addLayout(batchForm);
  mCollectionFormat=new QComboBox;mCollectionFormat->setObjectName(QStringLiteral("modelCollectionFormat"));
  mCollectionFormat->addItem(QString(),QVariant(static_cast<int>(ModelExportFormat::Ply)));
  mCollectionFormat->addItem(QString(),QVariant(static_cast<int>(ModelExportFormat::Glb)));
  AppLanguage::bindComboItem(mCollectionFormat,0,AppLanguage::source("PLY（保留源属性）"));
  AppLanguage::bindComboItem(mCollectionFormat,1,AppLanguage::source("GLB（场景位置与高斯外观）"));
  batchForm->addRow(AppLanguage::text(new QLabel,AppLanguage::source("文件格式")),mCollectionFormat);
  mCollectionDirectory=new QLineEdit;mCollectionDirectory->setObjectName(QStringLiteral("modelCollectionDirectory"));
  AppLanguage::bind(mCollectionDirectory,"placeholderText",AppLanguage::source("输入新的输出目录，或先选择父目录"));
  auto *folder=AppLanguage::text(new QPushButton,AppLanguage::source("选择父目录…"));
  batchForm->addRow(AppLanguage::text(new QLabel,AppLanguage::source("新建输出目录")),mCollectionDirectory);
  collection->addWidget(folder,0,Qt::AlignLeft);
  auto *note=AppLanguage::text(new QLabel,AppLanguage::source("使用同一场景坐标；未标定的比例不会当作米制。失败或取消时不发布目录，原模型和工程保持不变。"));
  note->setWordWrap(true);collection->addWidget(note);
  connect(folder,&QPushButton::clicked,this,[this]{
    const auto previous=QSettings().value(QStringLiteral("export/collectionParent")).toString();
    const auto chosen=QFileDialog::getExistingDirectory(this,QCoreApplication::translate("Workbench","选择模型集合的父目录"),
      mCollectionDirectory->text().isEmpty()?previous:QFileInfo(mCollectionDirectory->text()).absolutePath());
    if(chosen.isEmpty())return;
    QDir dir(chosen);const auto base=QCoreApplication::translate("Workbench","导出的模型");
    QString name=base;for(int i=2;i<10000&&dir.exists(name);++i)name=base+QLatin1Char('-')+QString::number(i);
    mCollectionDirectory->setText(QDir::toNativeSeparators(dir.filePath(name)));
  });
  mCollectionPane->hide();
  outer->addStretch(1);
  for (auto *combo : body->findChildren<QComboBox *>()) {
    combo->setMinimumContentsLength(8);
    combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  }
  for (auto *label : body->findChildren<QLabel *>()) {
    if (label->wordWrap())
      label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  }
  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
  auto *exportButton = buttons->addButton(QString(), QDialogButtonBox::AcceptRole);
  exportButton->setObjectName(QStringLiteral("confirmModelExport"));
  AppLanguage::bind(exportButton, "text", AppLanguage::source("导出"));
  layout->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::accepted, this, &ModelExportDialog::confirmExport);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  connect(browse, &QPushButton::clicked, this, &ModelExportDialog::chooseFile);
  connect(mFormat, &QComboBox::currentIndexChanged, this, [this] {
    const QFileInfo path(mPath->text());
    const auto format = static_cast<ModelExportFormat>(mFormat->currentData().toInt());
    const QStringList suffixes{QStringLiteral("ply"), QStringLiteral("glb"), QStringLiteral("obj"),
        QStringLiteral("stl"), QStringLiteral("xyz"), QStringLiteral("csv"), QStringLiteral("spz")};
    const QString base = suffixes.contains(path.suffix().toLower()) ? path.completeBaseName() : path.fileName();
    mPath->setText(path.dir().filePath(base + QLatin1Char('.') + modelExportSuffix(format)));
    refreshDescription();
  });
  connect(mCoordinates, &QComboBox::currentIndexChanged, this, [this] { refreshDescription(); });
  connect(mOutputUnit, &QComboBox::currentIndexChanged, this, [this] { refreshDescription(); });
  connect(mBakeSceneTransform,&QCheckBox::toggled,this,[this]{refreshDescription();});
  connect(mScope,&QComboBox::currentIndexChanged,this,[this]{refreshCollection();});
  connect(mCollectionFormat,&QComboBox::currentIndexChanged,this,[this]{refreshCollection();});
  AppLanguage::onChanged(this, [this] { refreshDescription();refreshCollection(); });
  refreshDescription();
}

void ModelExportDialog::setCollectionScopes(const QStringList &selected,const QStringList &visible,bool currentReady) {
  mSelectedSources=selected;mVisibleSources=visible;
  auto *model=qobject_cast<QStandardItemModel *>(mScope->model());
  model->item(0)->setEnabled(currentReady);model->item(1)->setEnabled(!selected.isEmpty());model->item(2)->setEnabled(!visible.isEmpty());
  mScopePane->show();
  mScope->setCurrentIndex(selected.size()>1?1:currentReady?0:!selected.isEmpty()?1:2);
  refreshCollection();
}

QString ModelExportDialog::exportScope() const {return mScope->currentData().toString();}
ModelExportFormat ModelExportDialog::collectionFormat() const {
  return static_cast<ModelExportFormat>(mCollectionFormat->currentData().toInt());
}
QString ModelExportDialog::collectionDirectory() const {
  const QString value=mCollectionDirectory->text();
  return value.trimmed().isEmpty()?QString():QDir::cleanPath(QDir::fromNativeSeparators(value));
}

static QString stationExchangeWarning() {
  return QCoreApplication::translate("Workbench",
      "E57 点缺少颜色时写入占位色。此格式不保留站号、位姿、原始强度或有效标记。要保留这些信息，请用 PLY。");
}

void ModelExportDialog::refreshCollection() {
  const bool group=exportScope()!=QStringLiteral("current");mSinglePane->setVisible(!group);mCollectionPane->setVisible(group);
  if(!group)return;
  mCollectionDescription->setText(collectionFormat()==ModelExportFormat::Glb
      ? QCoreApplication::translate("Workbench","每个模型单独保存为米制 GLB，保留场景位置、旋转、缩放和裁剪。3DGS 保留椭球，2DGS 保留盘面（需支持 GSW_gaussian_surfels）；普通网格与点云按原类型导出。尺度未知或外观无法保留时，整个批次不发布。")
          + QLatin1Char('\n') + stationExchangeWarning()
      : QCoreApplication::translate("Workbench","每个模型导出为独立 PLY，保留完整源数据、裁剪、高斯属性和贴图，已应用场景变换。裁剪或编辑无法保真时将停止整个导出。"));
  const auto &sources=exportScope()==QStringLiteral("selected")?mSelectedSources:mVisibleSources;
  mCollectionCount->setText(QCoreApplication::translate("Workbench","待导出：%1 个模型").arg(sources.size()));
  mCollectionNames->clear();
  for(const auto &path:sources){
    auto *item=new QListWidgetItem(QFileInfo(path).fileName(),mCollectionNames);item->setToolTip(QDir::toNativeSeparators(path));
  }
}

ModelExportOptions ModelExportDialog::options() const {
  auto result = mSource;
  result.format = static_cast<ModelExportFormat>(mFormat->currentData().toInt());
  result.destinationPath = mPath->text();
  const bool recordedPly=result.format==ModelExportFormat::Ply&&mRecovery.preserve;
  result.applyTransform = recordedPly?mBakeSceneTransform->isChecked():mCoordinates->currentIndex() == 1;
  result.cameraCoordinateRecovery = result.format == ModelExportFormat::Ply && mCoordinates->currentIndex() >= 2
      ? mCoordinates->currentData().toString() : QString();
  if (recordedPly && mCoordinates->currentIndex() == 0) {
    if (mRecovery.preserve) result.cameraCoordinateRecovery = QStringLiteral("preserve");
  }
  result.cameraOutputUnit = mOutputUnit->isEnabled() ? mOutputUnit->currentData().toString() : QString();
  result.spzVersion = mSpzVersion->currentData().toInt();
  result.spzQuality = mSpzQuality->currentIndex();
  result.spzMaximumShDegree = mSpzShDegree->currentData().toInt();
  return result;
}

void ModelExportDialog::refreshDescription() {
  const auto format = static_cast<ModelExportFormat>(mFormat->currentData().toInt());
  const bool gaussianPly = mGaussian && format == ModelExportFormat::Ply;
  const bool recordedPly=format==ModelExportFormat::Ply&&mRecovery.preserve;
  const bool spz = format == ModelExportFormat::Spz;
  const bool lidar=format==ModelExportFormat::Las||format==ModelExportFormat::Laz;
  mSpzOptions->setVisible(spz);
  const bool hasCoordinateRecord = QFileInfo::exists(cameraScaleMetadataPath(mSource.sourcePath));
  const bool recordedMetadataPly = format == ModelExportFormat::Ply && hasCoordinateRecord;
  mCoordinates->setEnabled(!spz&&!lidar);
  if (spz || lidar || ((recordedPly || recordedMetadataPly) && mCoordinates->currentIndex() == 1) || (!recordedPly && mCoordinates->currentIndex() >= 2))
    mCoordinates->setCurrentIndex(0);
  if (auto *model = qobject_cast<QStandardItemModel *>(mCoordinates->model())) {
    if (model->item(1)) model->item(1)->setEnabled(!recordedPly && !recordedMetadataPly && !spz && !lidar);
    for (int index = 2; index < mCoordinates->count(); ++index)
      if (model->item(index)) model->item(index)->setEnabled(recordedPly);
  }
  mBakeSceneTransform->setVisible(recordedPly);mBakeSceneTransform->setEnabled(recordedPly);
  mOutputUnit->setEnabled(recordedPly && mRecovery.metric);
  const QString mode=mCoordinates->currentData().toString();
  const QString outputFrame=mode==QStringLiteral("metric")||mode==QStringLiteral("canonical")?QStringLiteral("canonical"):
      mode.isEmpty()||mode==QStringLiteral("preserve")?mRecovery.currentFrame:mode;
  const QString defaultUnit=mode==QStringLiteral("source")?mRecovery.sourceUnit:mode==QStringLiteral("training")?QStringLiteral("training"):
      outputFrame==QStringLiteral("canonical")?(mRecovery.metric?QStringLiteral("m"):QStringLiteral("unknown")):mRecovery.currentUnit;
  mCoordinateInfo->setText(QCoreApplication::translate("Workbench", "当前文件：%1 · %2\n输出：%3 · %4\n尺度来源：%5（坐标转换不代表独立精度验证）")
      .arg(mRecovery.currentFrame.isEmpty()?QStringLiteral("unknown"):mRecovery.currentFrame,
           mRecovery.currentUnit.isEmpty()?QStringLiteral("unknown"):mRecovery.currentUnit,
           outputFrame,
           mOutputUnit->isEnabled() && !mOutputUnit->currentData().toString().isEmpty()
               ? mOutputUnit->currentData().toString() : defaultUnit,
           mRecovery.scaleStatus.isEmpty()?QStringLiteral("unknown"):mRecovery.scaleStatus));
  QString description;
  switch (format) {
  case ModelExportFormat::Las:
  case ModelExportFormat::Laz:
    description=QCoreApplication::translate("Workbench","导出完整源点云而非视口抽样。LAS/LAZ 来源保留整数坐标、比例、偏移、回波、分类与已声明的坐标系。其他点云将坐标量化为 LAS 整数；不烘焙场景变换，无法保真的字段会阻止导出。");break;
  case ModelExportFormat::Spz:
    description = QCoreApplication::translate("Workbench", "SPZ 保留高斯尺度、旋转、不透明度与所选球谐外观；有损量化，不减少高斯数量。仅导出原始坐标，范围须在 ±2048 源单位内；不保存 CRS、单位和自定义属性。v4 更快，v3 用于旧版查看器。降低球谐阶数会减少视角相关细节；高精度也不是无损。取消将在当前编解码阶段结束后生效。"); break;
  case ModelExportFormat::Ply:
    description = QCoreApplication::translate("Workbench", "保留 PLY 顶点属性、网格拓扑与 UV；贴图复制到配套资源目录。原始文件不会被修改。"); break;
  case ModelExportFormat::Obj:
    description = QCoreApplication::translate("Workbench", "OBJ 导出三角面和已有的法线、UV。请连同 MTL 和贴图目录一起交付。部分软件会忽略顶点 RGB 扩展。无单位、CRS 或自定义属性，导入时请核对单位。工作台重开请用 PLY。"); break;
  case ModelExportFormat::Stl:
    description = QCoreApplication::translate("Workbench", "STL 仅保存三角形几何，不包含颜色、贴图或单位信息。"); break;
  case ModelExportFormat::Glb:
    if (mSource.recordedRepresentation == QStringLiteral("mesh")) {
      description = QCoreApplication::translate("Workbench", "网格 GLB 使用 Y 向上和米制，绝对尺度未知时拒绝导出。保存法线、已有的顶点色、UV 和贴图。顶点色与贴图同时存在时相乘。无自定义属性或标准 CRS。单文件须小于 4 GiB。工作台重开请用 PLY。");
      break;
    }
    description = mGaussian
      ? QCoreApplication::translate("Workbench", "3DGS 使用标准高斯椭球；2DGS 保留真实盘面，可在工作台重新打开，其他查看器需支持 GSW_gaussian_surfels。保留尺度、朝向、不透明度和 0–3 阶球谐；不会退化为中心点。不支持的模型请用 PLY。")
      : QCoreApplication::translate("Workbench", "GLB 保存完整网格或点云，嵌入颜色、法线、UV 与贴图；按可追溯尺度转换为 Y 向上和米制。绝对尺度未知时拒绝导出，不假定 1 单位 = 1 m。单文件须小于 4 GiB。"); break;
  case ModelExportFormat::Xyz:
  case ModelExportFormat::Csv:
    description = QCoreApplication::translate("Workbench", "导出 X、Y、Z 与 RGB（0–255），不包含网格面、贴图或其他顶点属性。"); break;
  }
  if (mSource.surveySource.value("schema") == "gsw.e57_station/1") {
    if (lidar) {
      description += QLatin1Char('\n') + QCoreApplication::translate("Workbench",
          "LAS/LAZ 不记录 E57 站号和原始位姿。无强度通道时写入 0。请核对单位。要保留扫描站记录，请用 PLY。");
    } else if (format == ModelExportFormat::Xyz || format == ModelExportFormat::Csv || format == ModelExportFormat::Glb) {
      description += QLatin1Char('\n') + stationExchangeWarning();
    } else if (format == ModelExportFormat::Ply) {
      description += QLatin1Char('\n') + QCoreApplication::translate("Workbench",
          "保留 E57 站号、原始位姿及已有的原始颜色、强度和有效标记。要保留图层显隐和强度显示设置，请保存工程。");
    }
  }
  if (mSource.recordedRepresentation == QStringLiteral("mesh") && format == ModelExportFormat::Ply)
    description += QLatin1Char('\n') + QCoreApplication::translate("Workbench", "UV 网格未声明贴图时会查找同名图片，请核对来源。已声明的贴图缺失时请先找回原图。移动 PLY 时请一并移动资源目录。");
  if (!recordedPly && !spz && !lidar) {
    description += QLatin1Char('\n') + QCoreApplication::translate("Workbench",
        "原始坐标保留源单位；场景坐标应用模型变换，并在源单位与场景参考单位均已声明时换算到场景参考单位。单位未知时保留数值，不猜测物理比例。GLB 随后按格式约定转换为米制。");
  }
  if (mGaussian && format==ModelExportFormat::Glb &&
      !(mCoordinates->currentIndex()==1 && mSource.sceneUnitDeclared
          ? mSource.sceneUnit==SceneLengthUnit::Metres || mSource.sceneUnit==SceneLengthUnit::Centimetres || mSource.sceneUnit==SceneLengthUnit::Millimetres
          : sceneMetresPerCoordinate(mSource.coordinates).has_value()))
    description+=QLatin1Char('\n')+QCoreApplication::translate("Workbench","绝对尺度未知，不能将任意单位静默导出为米制 GLB。请先提供可追溯的尺度依据。");
  if (recordedPly) {
    description += QLatin1Char('\n') + QCoreApplication::translate("Workbench", "共享 PLY 路线保留点、网格或高斯属性，并将模型、相机、裁剪和资源绑定到同一变换记录。场景编辑另存，不会修改原始模型或完整检查点；用户缩放不是独立尺度检核。");
    description += QLatin1Char('\n') + QCoreApplication::translate("Workbench",
        "带来源记录的 PLY 保留模型与相机的共同坐标链，仅接受正等比相似变换；不支持镜像或非等比缩放。通过“同时应用当前模型的场景变换”烘焙，不绕过来源验证。");
  } else if (recordedMetadataPly) {
    description += QLatin1Char('\n') + QCoreApplication::translate("Workbench",
        "此模型的坐标来源记录尚未通过验证，不能绕过记录进行场景坐标烘焙。请检查来源记录后重试。");
  } else if (gaussianPly) {
    if (mCoordinates->currentIndex() == 1) {
      description += QLatin1Char('\n') + QCoreApplication::translate("Workbench",
          "场景坐标模式为 3DGS/2DGS 烘焙中心、尺度、方向和球谐外观；相关数值会重算，并非逐字节复制。自定义属性保持原值，不推测其几何含义。");
      description += QLatin1Char('\n') + QCoreApplication::translate("Workbench",
          "严格保真：非等比缩放遇到非零方向球谐系数时拒绝导出；请改用等比缩放或原始坐标。不会近似外观或丢弃属性。");
    } else {
      description += QLatin1Char('\n') + QCoreApplication::translate("Workbench",
          "原始坐标模式保留 3DGS/2DGS 的全部高斯和自定义属性，不应用模型变换。");
    }
  } else if (mGaussian && (format == ModelExportFormat::Xyz || format == ModelExportFormat::Csv)) {
    description += QLatin1Char('\n') + QCoreApplication::translate("Workbench",
        "注意：此格式仅导出高斯中心点及基础颜色，不包含高斯尺度、旋转、不透明度或球谐外观。");
  }
  const bool textFormat = format == ModelExportFormat::Xyz || format == ModelExportFormat::Csv;
  if (mSavedTextLayer) {
    mSavedTextLayer->setVisible(textFormat);
  } else if (textFormat && mSource.surveySource.value("schema") == "gsw.text_points/1") {
    description += QLatin1Char('\n') + QCoreApplication::translate("Workbench",
        "原始属性 CSV 的图层标识仅适用于已保存的单文件工程。请核对当前图层、原始属性、单位和未保存的更改。");
  }
  mDescription->setText(description);
}

void ModelExportDialog::chooseFile() {
  const auto format = static_cast<ModelExportFormat>(mFormat->currentData().toInt());
  const QString filter = QStringLiteral("%1 (*.%2)").arg(modelExportSuffix(format).toUpper(), modelExportSuffix(format));
  const QString path = QFileDialog::getSaveFileName(this, QCoreApplication::translate("Workbench", "导出模型"),
      mPath->text(), filter, nullptr, QFileDialog::DontConfirmOverwrite);
  if (!path.isEmpty()) mPath->setText(path);
}

void ModelExportDialog::confirmExport() {
  if(exportScope()!=QStringLiteral("current")) {
    const QFileInfo dest(collectionDirectory());
    const auto &sources=exportScope()==QStringLiteral("selected")?mSelectedSources:mVisibleSources;
    if(sources.isEmpty()||collectionDirectory().trimmed().isEmpty()||!dest.isAbsolute()||!dest.dir().exists()||
       dest.fileName().isEmpty()||dest.exists()||dest.isSymLink()||dest.isJunction()){
      QMessageBox::warning(this,QCoreApplication::translate("Workbench","无法导出模型"),
        QCoreApplication::translate("Workbench","请选择已有父目录中的新目录；不会覆盖或合并已有文件夹。"));return;
    }
    accept();return;
  }
  const auto format = static_cast<ModelExportFormat>(mFormat->currentData().toInt());
  QString path = mPath->text();
  if (path.trimmed().isEmpty()) return;
  const QString suffix = QLatin1Char('.') + modelExportSuffix(format);
  if (!path.endsWith(suffix, Qt::CaseInsensitive)) path += suffix;
  mPath->setText(path);
  const QFileInfo target(path);
  if (format == ModelExportFormat::Ply && (mCoordinates->currentIndex() >= 2 ||
      mRecovery.preserve) &&
      (target.exists() || QFileInfo::exists(cameraScaleMetadataPath(path)) ||
       QFileInfo::exists(target.dir().filePath(target.completeBaseName()+QStringLiteral(".cameras.json"))))) {
    QMessageBox::warning(this, QCoreApplication::translate("Workbench", "无法导出模型"),
        QCoreApplication::translate("Workbench", "坐标恢复必须另存为新文件，不能覆盖已有模型或尺度记录。"));
    return;
  }
  for (const QString &protectedPath : mProtectedPaths) {
    const QFileInfo source(protectedPath);
    if (target.absoluteFilePath().compare(source.absoluteFilePath(), Qt::CaseInsensitive) == 0 ||
        (target.exists() && target.canonicalFilePath().compare(source.canonicalFilePath(), Qt::CaseInsensitive) == 0)) {
      QMessageBox::warning(this, QCoreApplication::translate("Workbench", "无法导出模型"),
          QCoreApplication::translate("Workbench", "请另选文件名，不能覆盖工程文件或已加载的模型源文件。"));
      return;
    }
  }
  if (target.exists() && QMessageBox::question(this, QCoreApplication::translate("Workbench", "替换导出文件"),
      QCoreApplication::translate("Workbench", "文件已存在，是否替换？\n%1").arg(QDir::toNativeSeparators(path)),
      QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
  accept();
}
} // namespace gsw
