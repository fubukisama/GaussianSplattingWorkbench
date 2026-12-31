#include "ReconstructionReviewDialog.h"
#include "AppLanguage.h"
#include "AppTheme.h"
#include "CameraPhotoIO.h"
#include "DiagnosticSummary.h"
#include "NativeViewport.h"
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFileDialog>
#include <QTemporaryFile>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QHeaderView>
#include <QHideEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QScopedValueRollback>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSortFilterProxyModel>
#include <QSplitter>
#include <QStandardItemModel>
#include <QTableView>
#include <QThreadPool>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <array>
#include <atomic>
#include <utility>
namespace gsw {
namespace {
QString text(const char *s) { return QCoreApplication::translate("Workbench",s); }
QString stateText(const QString &s) {
  if(s==QStringLiteral("registered"))return text(AppLanguage::source("已注册"));
  if(s==QStringLiteral("unregistered"))return text(AppLanguage::source("未注册（原因未知）"));
  if(s==QStringLiteral("posed"))return text(AppLanguage::source("已知位姿（SfM 注册率不适用）"));
  if(s==QStringLiteral("missing"))return text(AppLanguage::source("原图缺失或原始清单不可核对"));
  if(s==QStringLiteral("conflict"))return text(AppLanguage::source("图像身份冲突"));
  return text(AppLanguage::source("不可核实"));
}
QString count(const QJsonValue &v) { return v.isDouble()?QString::number(v.toInt()):text(AppLanguage::source("不可用")); }
QString membership(const QJsonValue &v) { return v.isBool()?(v.toBool()?text(AppLanguage::source("是")):text(AppLanguage::source("否"))):text(AppLanguage::source("未知")); }
QString reasonText(const QString &code) {
  if(code==QStringLiteral("too_few_views"))return text(AppLanguage::source("注册照片过少"));
  if(code==QStringLiteral("too_few_points"))return text(AppLanguage::source("有效稀疏点不足"));
  if(code==QStringLiteral("invalid_points"))return text(AppLanguage::source("稀疏点或轨迹无效"));
  if(code==QStringLiteral("low_coverage"))return text(AppLanguage::source("注册覆盖不足"));
  if(code==QStringLiteral("input_mismatch"))return text(AppLanguage::source("输入照片数量不匹配"));
  return text(AppLanguage::source("模型文件无效"));
}
// The outer scroll area owns the preview. Only the table scrolls across
// columns, so a long translation never widens the entire dialog.
class ReviewTable final : public QTableView {
public:
  explicit ReviewTable(QWidget *parent) : QTableView(parent) {
    setHorizontalScrollMode(ScrollPerPixel);
    setWordWrap(false);
    horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    connect(horizontalHeader(), &QHeaderView::sectionResized, this,
            [this](int column, int, int size) {
      if (fitting || !initialized || column < 0 || column >= int(preferred.size())) return;
      preferred[column] = size;
      scheduleFit();
    });
  }

  void scheduleFit() {
    if (queued) return;
    queued = true;
    QTimer::singleShot(0, this, [this] { queued = false; fit(); });
  }

  void showQualityColumns(bool enabled) {
    mQuality=enabled;
    scheduleFit();
  }

protected:
  void resizeEvent(QResizeEvent *event) override {
    QTableView::resizeEvent(event);
    scheduleFit();
  }
  void changeEvent(QEvent *event) override {
    QTableView::changeEvent(event);
    if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
      scheduleFit();
  }

private:
  std::array<int, 6> preferred{};
  bool fitting = false, initialized = false, queued = false, mQuality = false;

  void fit() {
    auto *header = horizontalHeader();
    if (!model() || header->count() != int(preferred.size())) return;
    QScopedValueRollback<bool> guard(fitting, true);
    const int scale = qApp->property("gswUiScalePercent").toInt();
    QFont label = header->font();
    label.setBold(true);
    const QFontMetrics metrics(label);
    auto widths = preferred;
    for (int i = 0; i < header->count(); ++i) {
      const auto title = model()->headerData(i, Qt::Horizontal).toString();
      const int ink = metrics.horizontalAdvance(title) + AppTheme::scaled(16, scale);
      widths[i] = std::max({widths[i], header->sectionSizeHint(i), ink});
    }
    if (mQuality && !preferred[5]) {
      const auto fm=fontMetrics();
      for (auto flag:{"reprojection","soft","unregistered","few_matches","no_tracks","low_texture"})
        widths[5]=std::max(widths[5],fm.horizontalAdvance(diagnostic::describe(QLatin1String(flag)))+12);
      for (int i=1;i<=4;++i)
        widths[i]=std::max(widths[i],fm.horizontalAdvance(QStringLiteral("100.00"))+10);
    }
    // Give space left after the last wholly visible column to filenames.
    // A manual width is a preference, not replaced by a temporary font floor.
    if (!preferred[0]) {
      int extra = viewport()->width() - widths[0];
      for (int i = 1; i < header->count() && extra >= widths[i]; ++i)
        extra -= widths[i];
      widths[0] += std::max(0, extra);
    }
    for (int i = 0; i < header->count(); ++i)
      if (columnWidth(i) != widths[i]) setColumnWidth(i, widths[i]);
    const int row = std::max(AppTheme::scaled(26, scale), fontMetrics().height() + AppTheme::scaled(8, scale));
    if (verticalHeader()->defaultSectionSize() != row) verticalHeader()->setDefaultSectionSize(row);
    const int height = 2 * frameWidth() + header->sizeHint().height() +
        3 * verticalHeader()->defaultSectionSize() + horizontalScrollBar()->sizeHint().height();
    if (minimumHeight() != height) setMinimumHeight(height);
    initialized = true;
  }
};

class Filter final : public QSortFilterProxyModel {
public:
  QString status, search;
  void apply(){invalidateFilter();}
  bool filterAcceptsRow(int row,const QModelIndex &parent)const override {
    const auto item=sourceModel()->index(row,0,parent).data(Qt::UserRole).toJsonObject();
    const QString s=item.value(QStringLiteral("status")).toString();
    const bool flagged=!item["quality"].toObject()["flags"].toArray().isEmpty();
    return (status.isEmpty()||s==status||(status=="flagged"&&flagged)||
        (status==QStringLiteral("abnormal")&&s!=QStringLiteral("registered")&&s!=QStringLiteral("unregistered")&&s!=QStringLiteral("posed")))&&
        item.value(QStringLiteral("name")).toString().contains(search,Qt::CaseInsensitive);
  }
};
}
class ReconstructionReviewDialog::State {
public:
  QString dataset,python,backend,camera,identity,modelDirectory;QProcessEnvironment environment;
  QJsonObject report;QProcess *process=nullptr;quint64 generation=0,imageGeneration=0;
  QHash<QString, CameraPhotoReference> photoRefs;
  QThreadPool *imagePool=nullptr;std::shared_ptr<std::atomic<quint64>> imageEpoch=std::make_shared<std::atomic<quint64>>(0);
  QByteArray output; bool pending=false,expired=false;
  QLabel *summary=nullptr,*details=nullptr,*image=nullptr;
  QToolButton *diagnosticsToggle=nullptr;
  QPlainTextEdit *diagnostics=nullptr;
  QBoxLayout *groupRow=nullptr;
  QBoxLayout *searchRow=nullptr;
  QComboBox *groups=nullptr,*filter=nullptr;QLineEdit *search=nullptr;
  ReviewTable *table=nullptr;QStandardItemModel *model=nullptr;Filter *proxy=nullptr;
  QPushButton *locate=nullptr,*photo=nullptr,*restore=nullptr;NativeViewport *viewport=nullptr;QSplitter *split=nullptr;
  QCheckBox *showPhotos=nullptr;
  QCheckBox *quality=nullptr;
  QComboBox *coverage=nullptr,*region=nullptr;
  QLabel *legend=nullptr,*message=nullptr;
  QPushButton *save=nullptr;
  int iteration=0;
  QString exportPath;
  const char *resultMessage=nullptr;
};
ReconstructionReviewDialog::ReconstructionReviewDialog(const QString &dataset,const QString &python,const QString &backend,
    const QProcessEnvironment &environment,const QString &camera,const QString &identity,QWidget *parent)
    :QDialog(parent),m(std::make_unique<State>()) {
  m->dataset=dataset;m->python=python;m->backend=backend;m->environment=environment;m->camera=camera;m->identity=identity;
  m->imagePool=new QThreadPool(this);m->imagePool->setMaxThreadCount(1);
  setObjectName(QStringLiteral("reconstructionReviewDialog"));
  AppLanguage::bind(this,"windowTitle",AppLanguage::source("重建质检（只读）"));resize(1080,740);setMinimumSize(360,300);
  auto *layout=new QVBoxLayout(this);
  auto *scroll=new QScrollArea(this);scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);
  auto *body=new QWidget(scroll);auto *bodyLayout=new QVBoxLayout(body);scroll->setWidget(body);layout->addWidget(scroll,1);
  m->summary=new QLabel(body);m->summary->setObjectName(QStringLiteral("reviewSummary"));m->summary->setTextFormat(Qt::PlainText);m->summary->setWordWrap(true);bodyLayout->addWidget(m->summary);
  m->groupRow = new QBoxLayout(QBoxLayout::LeftToRight);
  bodyLayout->addLayout(m->groupRow);
  m->groups = new QComboBox(body);
  m->groups->setObjectName(QStringLiteral("reviewGroups"));
  m->groups->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  m->groups->setMinimumContentsLength(10);
  m->groupRow->addWidget(m->groups, 1);
  m->diagnosticsToggle = new QToolButton(body);
  m->diagnosticsToggle->setObjectName(QStringLiteral("reviewDiagnosticsToggle"));
  m->diagnosticsToggle->setCheckable(true);
  m->diagnosticsToggle->setFocusPolicy(Qt::StrongFocus);
  m->diagnosticsToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  m->diagnosticsToggle->setArrowType(Qt::RightArrow);
  m->groupRow->addWidget(m->diagnosticsToggle, 0, Qt::AlignLeft);
  m->diagnostics = new QPlainTextEdit(body);
  m->diagnostics->setObjectName(QStringLiteral("reviewDiagnostics"));
  AppLanguage::bind(m->diagnostics, "accessibleName", AppLanguage::source("数据集与诊断"));
  m->diagnostics->setReadOnly(true);
  m->diagnostics->setTabChangesFocus(true);
  m->diagnostics->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
  m->diagnostics->hide();
  bodyLayout->addWidget(m->diagnostics);
  connect(m->diagnosticsToggle, &QToolButton::toggled, this, [this](bool expanded) {
    m->diagnosticsToggle->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
    m->diagnostics->setVisible(expanded);
  });
  m->searchRow = new QBoxLayout(QBoxLayout::LeftToRight);
  bodyLayout->addLayout(m->searchRow);
  m->filter=new QComboBox(body);m->filter->setObjectName(QStringLiteral("reviewFilter"));
  for(const auto &id:{QString(),QStringLiteral("registered"),QStringLiteral("unregistered"),QStringLiteral("abnormal"),QStringLiteral("flagged")})m->filter->addItem(QString(),QVariant(id));
  m->filter->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  m->filter->setMinimumContentsLength(12);
  m->searchRow->addWidget(m->filter, 2);
  m->search = new QLineEdit(body);
  m->search->setObjectName(QStringLiteral("reviewSearch"));
  m->search->setClearButtonEnabled(true);
  AppLanguage::bind(m->search, "placeholderText", AppLanguage::source("按完整相对文件名搜索"));
  AppLanguage::bind(m->search, "accessibleName", AppLanguage::source("按完整相对文件名搜索"));
  m->searchRow->addWidget(m->search, 3);
  auto *findPhoto = new QShortcut(QKeySequence::Find, this);
  findPhoto->setContext(Qt::WidgetWithChildrenShortcut);
  connect(findPhoto, &QShortcut::activated, this, [this, scroll] {
    m->search->setFocus(Qt::ShortcutFocusReason);
    m->search->selectAll();
    scroll->ensureWidgetVisible(m->search);
  });
  m->quality=AppLanguage::text(new QCheckBox(body),AppLanguage::source("质量指标"));
  m->quality->setObjectName(QStringLiteral("reviewQuality"));
  m->searchRow->addWidget(m->quality);
  m->split=new QSplitter(Qt::Horizontal,body);bodyLayout->addWidget(m->split,1);
  m->table=new ReviewTable(m->split);m->table->setObjectName(QStringLiteral("reviewImages"));m->table->setSelectionBehavior(QAbstractItemView::SelectRows);m->table->setSelectionMode(QAbstractItemView::SingleSelection);
  m->table->setEditTriggers(QAbstractItemView::NoEditTriggers);m->model=new QStandardItemModel(this);m->model->setColumnCount(6);
  m->proxy=new Filter;m->proxy->setParent(this);m->proxy->setSourceModel(m->model);m->proxy->setDynamicSortFilter(false);m->table->setModel(m->proxy);
  m->split->setCollapsible(0, false);
  auto *right=new QWidget(m->split);auto *rightLayout=new QVBoxLayout(right);
  m->image=new QLabel(right);m->image->setObjectName(QStringLiteral("reviewThumbnail"));m->image->setAlignment(Qt::AlignCenter);m->image->setMinimumHeight(120);m->image->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);rightLayout->addWidget(m->image);
  m->details=new QLabel(right);m->details->setObjectName(QStringLiteral("reviewDetails"));m->details->setTextFormat(Qt::PlainText);m->details->setWordWrap(true);rightLayout->addWidget(m->details);
  m->showPhotos=AppLanguage::text(new QCheckBox(right),AppLanguage::source("照片缩略图"));
  m->showPhotos->setObjectName(QStringLiteral("reviewShowCameraPhotos"));
  m->showPhotos->setEnabled(false);
  rightLayout->addWidget(m->showPhotos);
  m->coverage=new QComboBox(right);
  m->coverage->setObjectName(QStringLiteral("reviewCoverage"));
  m->region=new QComboBox(right);
  m->region->setObjectName(QStringLiteral("reviewRegion"));
  for (auto *box : {m->coverage,m->region}) {
    box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    box->setMinimumContentsLength(10);
    rightLayout->addWidget(box);
  }
  m->region->hide();
  m->legend=new QLabel(right);
  m->legend->setObjectName(QStringLiteral("reviewCoverageLegend"));
  m->legend->setWordWrap(true);
  m->legend->setTextFormat(Qt::PlainText);
  m->legend->hide();
  rightLayout->addWidget(m->legend);
  m->viewport=new NativeViewport(right);m->viewport->setObjectName(QStringLiteral("reviewSparseViewport"));m->viewport->setEditToolsLocked(true);m->viewport->setMinimumSize(220,180);rightLayout->addWidget(m->viewport,1);
  connect(m->showPhotos,&QCheckBox::toggled,m->viewport,&NativeViewport::setShowCameraPhotos);
  connect(m->viewport,&NativeViewport::cameraCardActivated,this,[this](qsizetype index,bool open){
    if(m->expired||m->pending||stale()){invalidate();return;}
    const auto id=m->viewport->cameraPhotoViewId(index);
    for(int i=0;i<m->model->rowCount();++i) {
      const auto source=m->model->index(i,0);
      if(source.data(Qt::UserRole).toJsonObject().value(QStringLiteral("id")).toString()!=id)continue;
      auto row=m->proxy->mapFromSource(source);
      if(!row.isValid()) {
        m->filter->setCurrentIndex(0);
        m->search->clear();
        row=m->proxy->mapFromSource(source);
      }
      if(!row.isValid())return;
      m->table->setCurrentIndex(row);
      m->table->scrollTo(row);
      if(open&&m->photo->isEnabled())loadImage(true);
      return;
    }
  });
  m->message=new QLabel(body);
  m->message->setObjectName(QStringLiteral("reviewAdvice"));
  m->message->setTextFormat(Qt::PlainText);
  m->message->setWordWrap(true);
  bodyLayout->addWidget(m->message);
  auto *buttons=new QGridLayout;layout->addLayout(buttons);
  m->photo=AppLanguage::text(new QPushButton(this),AppLanguage::source("查看原图"));m->photo->setObjectName(QStringLiteral("reviewOpenPhoto"));buttons->addWidget(m->photo,0,0);
  m->locate=AppLanguage::text(new QPushButton(this),AppLanguage::source("定位相机"));m->locate->setObjectName(QStringLiteral("reviewLocateCamera"));buttons->addWidget(m->locate,0,1);
  m->restore=AppLanguage::text(new QPushButton(this),AppLanguage::source("返回原视角"));m->restore->setObjectName(QStringLiteral("reviewRestoreView"));buttons->addWidget(m->restore,1,0);
  auto *reload=AppLanguage::text(new QPushButton(this),AppLanguage::source("重新检查"));buttons->addWidget(reload,1,1);
  auto *close=AppLanguage::text(new QPushButton(this),AppLanguage::source("关闭"));buttons->addWidget(close,2,1);
  m->save=AppLanguage::text(new QPushButton(this),AppLanguage::source("导出质检报告…"));
  m->save->setObjectName(QStringLiteral("reviewExport"));
  buttons->addWidget(m->save,2,0);
  connect(m->save,&QPushButton::clicked,this,&ReconstructionReviewDialog::chooseReport);
  connect(m->quality,&QCheckBox::toggled,this,&ReconstructionReviewDialog::refreshLanguage);
  connect(m->coverage,qOverload<int>(&QComboBox::currentIndexChanged),this,&ReconstructionReviewDialog::showCoverage);
  connect(m->region,qOverload<int>(&QComboBox::currentIndexChanged),this,&ReconstructionReviewDialog::focusRegion);
  connect(close,&QPushButton::clicked,this,&QDialog::reject);connect(reload,&QPushButton::clicked,this,[this]{inspect(m->groups->currentData().toString());});
  connect(m->groups,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{inspect(m->groups->currentData().toString());});
  connect(m->filter,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{m->proxy->status=m->filter->currentData().toString();m->proxy->apply();selectCurrent();});
  connect(m->search,&QLineEdit::textChanged,this,[this](const QString &s){m->proxy->search=s;m->proxy->apply();selectCurrent();});
  connect(m->table->selectionModel(),&QItemSelectionModel::currentRowChanged,this,[this]{selectCurrent();});
  connect(m->table,&QTableView::doubleClicked,this,[this]{locate();});connect(m->locate,&QPushButton::clicked,this,&ReconstructionReviewDialog::locate);
  connect(m->restore,&QPushButton::clicked,m->viewport,&NativeViewport::restoreSourceCameraView);connect(m->photo,&QPushButton::clicked,this,[this]{loadImage(true);});
  AppLanguage::onChanged(this,[this]{refreshLanguage();});
  auto *timer=new QTimer(this);connect(timer,&QTimer::timeout,this,[this]{if(isVisible()&&!m->pending&&!m->report.isEmpty()&&stale())invalidate();});timer->start(2000);
  refreshLanguage();QTimer::singleShot(0,this,[this]{if(isVisible())inspect();});
}
ReconstructionReviewDialog::~ReconstructionReviewDialog(){cancel();}
QJsonObject ReconstructionReviewDialog::report()const{return m->report;}
bool ReconstructionReviewDialog::busy()const{return m->pending;}
void ReconstructionReviewDialog::cancel() {
  ++m->generation;
  ++m->imageGeneration;
  m->imageEpoch->store(m->imageGeneration);
  m->imagePool->clear();
  m->pending = false;
  auto *process = std::exchange(m->process, nullptr);
  if (!process) return;
  process->disconnect(this);
  if (process->state() == QProcess::NotRunning) {
    process->deleteLater();
    return;
  }

  // exec() can return and destroy this dialog before Qt observes the exit.
  // Keep just this cancelled helper alive until it stops, including a failed start.
  process->setParent(QCoreApplication::instance());
  connect(process, &QProcess::stateChanged, process, [process](QProcess::ProcessState state) {
    if (state == QProcess::NotRunning) process->deleteLater();
  });
  if (process->state() == QProcess::Starting)
    connect(process, &QProcess::started, process, &QProcess::kill);
  else
    process->kill();
}
void ReconstructionReviewDialog::hideEvent(QHideEvent *e){cancel();m->viewport->restoreSourceCameraView();QDialog::hideEvent(e);}
void ReconstructionReviewDialog::keyPressEvent(QKeyEvent *event) {
  if (event->key() == Qt::Key_Escape && event->modifiers() == Qt::NoModifier &&
      !m->search->text().isEmpty()) {
    m->search->clear();
    event->accept();
    return;
  }
  QDialog::keyPressEvent(event);
}
void ReconstructionReviewDialog::resizeEvent(QResizeEvent *e) {
  const bool narrow = width() < 760;
  m->split->setOrientation(narrow ? Qt::Vertical : Qt::Horizontal);
  m->groupRow->setDirection(narrow ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
  m->searchRow->setDirection(narrow ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
  // Let the read-only details scroll first, leaving room for the list even
  // with the disclosure open at large UI scales.
  m->diagnostics->setMaximumHeight(std::max(96, height() / 6));
  QDialog::resizeEvent(e);
}
bool ReconstructionReviewDialog::stale()const {
  const QString root=m->report.value(QStringLiteral("dataset")).toString();
  const auto changed=[](const QString &root,const QJsonArray &files) {
  for(const auto &value:files) {
    const auto s=value.toObject();const QFileInfo file(QDir(root).filePath(s.value(QStringLiteral("path")).toString()));
    if(s.value(QStringLiteral("missing")).toBool()){if(file.exists())return true;continue;}
    if(s.value(QStringLiteral("directory")).toBool()){if(!file.isDir()||file.isSymLink())return true;continue;}
    if(!file.isFile()||file.isSymLink()||file.size()!=qint64(s.value(QStringLiteral("size")).toDouble())||file.lastModified().toMSecsSinceEpoch()!=s.value(QStringLiteral("modifiedNs")).toString().toLongLong()/1000000)return true;
  }
  return false;
  };
  const auto model=m->report["modelSource"].toObject();
  if (changed(root,m->report["snapshots"].toArray()) ||
      changed(model["root"].toString(),model["files"].toArray()))return true;
  const auto directories=m->report.value(QStringLiteral("directories")).toObject();
  for(auto i=directories.begin();i!=directories.end();++i)if(QFileInfo(QDir(root).filePath(i.key())).lastModified().toMSecsSinceEpoch()!=i.value().toString().toLongLong()/1000000)return true;
  return false;
}
void ReconstructionReviewDialog::invalidate(){m->expired=true;++m->imageGeneration;m->imageEpoch->store(m->imageGeneration);m->imagePool->clear();m->photoRefs.clear();m->image->clear();m->locate->setEnabled(false);m->photo->setEnabled(false);m->showPhotos->setEnabled(false);m->viewport->setCameraPhotoDataset({},{});m->viewport->restoreSourceCameraView();m->viewport->setEnabled(false);refreshLanguage();}
void ReconstructionReviewDialog::inspect(const QString &group){m->expired=false;request(group);}
void ReconstructionReviewDialog::setModelDirectory(const QString &directory,int iteration){
  cancel();m->modelDirectory=directory;m->iteration=iteration;m->report={};
}
void ReconstructionReviewDialog::request(const QString &group,const QString &action,const QString &rowId) {
  m->resultMessage=nullptr;
  cancel();m->pending=true;m->output.clear();m->locate->setEnabled(false);m->photo->setEnabled(false);m->viewport->setEnabled(false);m->table->setEnabled(false);m->details->clear();refreshReport();
  const auto generation=m->generation;const QString expected=m->report.value(QStringLiteral("identity")).toString();
  auto *process=new QProcess(this);m->process=process;process->setProcessEnvironment(m->environment);process->setWorkingDirectory(m->backend);
  QStringList args{QStringLiteral("-B"),QDir(m->backend).filePath(QStringLiteral("native/worker/reconstruction_review.py")),QStringLiteral("--backend-root"),m->backend,QStringLiteral("--dataset"),m->dataset};
  if(!group.isEmpty())args<<QStringLiteral("--group")<<group;
  if(!m->camera.isEmpty())args<<QStringLiteral("--camera-dataset")<<m->camera;
  if(!m->identity.isEmpty())args<<QStringLiteral("--expected-identity")<<m->identity;
  if(!m->modelDirectory.isEmpty())args<<QStringLiteral("--model-directory")<<m->modelDirectory;
  if (m->iteration>0) args<<"--iteration"<<QString::number(m->iteration);
  if (action.isEmpty()) args<<"--diagnostics";
  process->setProgram(m->python);process->setArguments(args);
  connect(process,&QProcess::readyReadStandardOutput,this,[this,process,generation]{if(generation!=m->generation)return;m->output+=process->readAllStandardOutput();if(m->output.size()>32*1024*1024){cancel();invalidate();emit inspectionFinished();}});
  connect(process,&QProcess::readyReadStandardError,this,[process]{process->readAllStandardError();});
  connect(process,&QProcess::errorOccurred,this,[this,process,generation](QProcess::ProcessError e){if(e==QProcess::FailedToStart&&generation==m->generation&&process==m->process){cancel();m->report={};invalidate();emit inspectionFinished();}});
  connect(process,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[this,process,generation,expected,action,rowId](int code,QProcess::ExitStatus status){
    if(generation!=m->generation||process!=m->process)return;
    m->output+=process->readAllStandardOutput();m->pending=false;m->process=nullptr;process->deleteLater();
    const auto report=m->output.size()<=32*1024*1024?QJsonDocument::fromJson(m->output).object():QJsonObject();
    if(code!=0||status!=QProcess::NormalExit||report.value(QStringLiteral("schema"))!=QStringLiteral("gsw.reconstruction_review/1")||!report.value(QStringLiteral("ready")).toBool()){
      m->report=report;invalidate();emit inspectionFinished();return;
    }
    if(!action.isEmpty()) {
      if(report.value(QStringLiteral("identity")).toString()!=expected){invalidate();emit inspectionFinished();return;}
      m->viewport->setEnabled(true);m->table->setEnabled(true);
      if(action==QStringLiteral("locate")) (void)m->viewport->setReviewCameraView(rowId);
      if(action=="export") exportReport();
      refreshReport();
      selectCurrent();emit inspectionFinished();return;
    }
    m->report=report;m->expired=false;m->photoRefs=cameraPhotoReferences(report);m->image->clear();m->model->removeRows(0,m->model->rowCount());
    {QSignalBlocker block(m->groups);m->groups->clear();for(const auto &g:report.value(QStringLiteral("groups")).toArray()){const QString id=g.toObject().value(QStringLiteral("id")).toString();m->groups->addItem(id,QVariant(id));}m->groups->setCurrentIndex(m->groups->findData(report.value(QStringLiteral("selectedGroup")).toString()));}
    for(const auto &v:report.value(QStringLiteral("rows")).toArray()) {QList<QStandardItem*> items;for(int i=0;i<6;++i)items.append(new QStandardItem);items[0]->setData(v.toObject(),Qt::UserRole);m->model->appendRow(items);}
    m->proxy->apply();m->table->setEnabled(true);
    {QSignalBlocker a(m->coverage),b(m->region);m->coverage->clear();m->region->clear();}
    refreshLanguage();showCoverage();selectCurrent();emit inspectionFinished();
  });
  // A cancelled process can outlive the dialog. Bind the callback to the dialog
  // and the deadline itself to the request, so either lifetime can end first.
  auto *deadline = new QTimer(process);
  deadline->setSingleShot(true);
  connect(deadline, &QTimer::timeout, this, [this, process, generation] {
    if (generation != m->generation || m->process != process) return;
    cancel();
    invalidate();
    emit inspectionFinished();
  });
  deadline->start(action.isEmpty() ? 180000 : 30000);
  process->start();
}
void ReconstructionReviewDialog::refreshLanguage() {
  const char *filters[]={AppLanguage::source("全部照片"),AppLanguage::source("已注册"),AppLanguage::source("未注册（原因未知）"),AppLanguage::source("缺文件或异常"),AppLanguage::source("需检查")};
  for(int i=0;i<5;++i)m->filter->setItemText(i,text(filters[i]));
  const bool quality=m->quality->isChecked();
  if (quality) {
    m->model->setHorizontalHeaderLabels({text(AppLanguage::source("照片（相对路径）")),
      text(AppLanguage::source("匹配点")),text(AppLanguage::source("均方根（px）")),
      text(AppLanguage::source("P95（px）")),text(AppLanguage::source("清晰度")),text(AppLanguage::source("提示"))});
  } else
  m->model->setHorizontalHeaderLabels({text(AppLanguage::source("照片（相对路径）")),text(AppLanguage::source("注册状态")),text(AppLanguage::source("原始输入")),text(AppLanguage::source("实际训练使用")),text(AppLanguage::source("数据划分")),text(AppLanguage::source("逐图误差（px）"))});
  for(int i=0;i<m->model->rowCount();++i){const auto row=m->model->item(i,0)->data(Qt::UserRole).toJsonObject();
    m->model->item(i,0)->setText(row.value(QStringLiteral("name")).toString());
    const auto q=row["quality"].toObject();
    const auto flags=diagnostic::descriptions(q["flags"]).join(QStringLiteral(" / "));
    m->model->item(i,0)->setToolTip(row["name"].toString()+QStringLiteral("\n")+flags);
    m->model->item(i,5)->setToolTip(flags);
    const auto number=[](const QJsonValue &v){
      return v.isDouble()?QString::number(v.toDouble(),'f',2):text(AppLanguage::source("不可用"));
    };
    if (quality) {
      int column=1;
      for (const auto &value:{q["matches"],row["perImageError"],q["p95"],q["sharpness"]}) {
        const auto formatted=column==1 ? count(value) : number(value);
        auto *cell=m->model->item(i,column++);
        cell->setText(value.isDouble()?formatted:QStringLiteral("—"));
        cell->setToolTip(formatted);
      }
      m->model->item(i,5)->setText(flags.isEmpty()?QStringLiteral("—"):flags);
      continue;
    }
    for (int col=1;col<=4;++col) m->model->item(i,col)->setToolTip({});
    m->model->item(i,1)->setText(stateText(row.value(QStringLiteral("status")).toString()));
    m->model->item(i,2)->setText(membership(row.value(QStringLiteral("original"))));m->model->item(i,3)->setText(membership(row.value(QStringLiteral("training"))));
    m->model->item(i,4)->setText(row.value(QStringLiteral("split")).toString(text(AppLanguage::source("未知"))));
    m->model->item(i,5)->setText(number(row["perImageError"]));
  }
  refreshCoverageLabels();
  m->table->showQualityColumns(quality);
  refreshReport();
  if (!m->expired && !m->pending) selectCurrent(false);
}

void ReconstructionReviewDialog::refreshReport() {
  // Restoring a report after camera navigation must not depend on a later
  // language change. Neither retranslation nor disclosure reloads photos.
  const auto &report = m->report;
  const auto diagnostics=report["diagnostics"].toObject();
  const auto risk=diagnostics["risk"].toObject();
  const bool ready=!m->pending && !m->expired && !risk.isEmpty();
  m->save->setEnabled(ready);
  m->quality->setEnabled(ready);
  m->coverage->setEnabled(ready && m->coverage->count()>1);
  m->region->setEnabled(ready);
  m->message->clear();
  QStringList details;
  int issues = 0;
  if (m->pending) {
    m->summary->setText(text(AppLanguage::source("正在只读检查照片与分组…")));
  } else if (m->expired) {
    m->summary->setText(text(AppLanguage::source("报告已过期或无法核实来源；请重新检查。定位和图片读取已禁用。")));
    details << text(AppLanguage::source("技术诊断（原始标识保留）：%1"))
                   .arg(report.value(QStringLiteral("diagnostic")).toString());
  } else if (!report.isEmpty()) {
    const bool registration = report.value(QStringLiteral("registrationApplicable")).toBool();
    const QString na = text(AppLanguage::source("不适用"));
    const QString unknown = text(AppLanguage::source("尚未准备或不可核实"));
    const auto groups = report.value(QStringLiteral("groups")).toArray();
    QString summary = text(AppLanguage::source("原始输入：%1 · 当前分组注册：%2 · 未注册：%3 · 实际训练使用：%4"))
        .arg(count(report.value(QStringLiteral("originalCount"))),
             registration ? count(report.value(QStringLiteral("registeredCount"))) : na,
             count(report.value(QStringLiteral("unregisteredCount"))),
             count(report.value(QStringLiteral("trainingCount"))));
    if (groups.isEmpty())
      summary += QLatin1Char('\n') + text(AppLanguage::source("尚未重建或来源受限；此窗口不会启动重建、训练或网格生成。"));
    if (ready) {
      summary+=QLatin1Char('\n')+diagnostic::brief(risk);
      const auto advice=diagnostic::descriptions(risk["actions"]);
      const auto reasons=diagnostic::descriptions(risk["reasons"]);
      if (!reasons.isEmpty()) {
        details << reasons.join(QStringLiteral(" / "));
        issues+=int(reasons.size());
      }
      details << advice;
      const auto thresholds=diagnostics["thresholds"].toObject();
      details << text(AppLanguage::source("复核条件：均方根 > %1 px，P95 > %2 px，匹配点 < %3，清晰度 < %4。"))
                  .arg(QString::number(thresholds["rmsPx"].toDouble()),QString::number(thresholds["p95Px"].toDouble()),
                       count(thresholds["matchesBelow"]),QString::number(thresholds["focusBelow"].toDouble(),'f',2));
      details << text(AppLanguage::source("清晰度是有纹理区域的相对细节指数（0–100），不是概率。无有效轨迹时不推算误差。诊断不代表几何精度。"));
      m->message->setText(m->resultMessage ? text(m->resultMessage) :
          advice.isEmpty() ? text(AppLanguage::source("只读诊断，不改变训练输入或主模型。")) : advice.join(QStringLiteral(" ")));
    }
    m->summary->setText(summary);
    details << text(AppLanguage::source("数据集")) + QStringLiteral(": ") +
                   QDir::toNativeSeparators(report.value(QStringLiteral("dataset")).toString())
            << text(AppLanguage::source("原始清单来源：%1 · 训练清单状态：%2"))
                   .arg(report.value(QStringLiteral("originalAvailable")).toBool()
                            ? report.value(QStringLiteral("originalSource")).toString()
                            : text(AppLanguage::source("原始清单不可核对")),
                        report.value(QStringLiteral("trainingStatus")).toString().startsWith(QStringLiteral("verified"))
                            ? text(AppLanguage::source("已验证的训练清单")) : unknown);
    for (const auto &entry : groups) {
      const auto group = entry.toObject();
      if (group.value(QStringLiteral("id")) != report.value(QStringLiteral("selectedGroup"))) continue;
      const auto error = group.value(QStringLiteral("meanReprojectionError"));
      QStringList reasons;
      for (const auto &reason : group.value(QStringLiteral("reasons")).toArray())
        reasons << reasonText(reason.toString()) + QStringLiteral(" [") + reason.toString() + QLatin1Char(']');
      if (registration) issues+=int(reasons.size());
      const auto diagnosis = reasons.isEmpty()
          ? text(AppLanguage::source("最低有效性检查通过（不是重建精度保证）。"))
          : reasons.join(QStringLiteral(" / "));
      details << text(AppLanguage::source("查看分组：%1 · 标定：%2 · 稀疏点：%3 · 有效稀疏点平均误差：%4 px\n实际训练分组：%5；查看其他分组不更改训练选择。准入原因（原始标识）：%6"))
                     .arg(group.value(QStringLiteral("id")).toString(),
                          count(group.value(QStringLiteral("cameraCount"))),
                          count(group.value(QStringLiteral("sparsePoints"))),
                          error.isDouble() ? QString::number(error.toDouble(), 'g', 5) : text(AppLanguage::source("不可用")),
                          report.value(QStringLiteral("actualTrainingGroup")).toString(unknown),
                          registration ? diagnosis : na);
      break;
    }
  } else {
    m->summary->clear();
  }
  m->diagnosticsToggle->setText(issues
      ? text(AppLanguage::source("数据集与诊断（%1 项提示）")).arg(issues)
      : text(AppLanguage::source("数据集与诊断")));
  m->diagnosticsToggle->setEnabled(!details.isEmpty());
  m->diagnostics->setPlainText(details.join(QLatin1Char('\n')));
  m->diagnostics->setVisible(!details.isEmpty() && m->diagnosticsToggle->isChecked());
}
void ReconstructionReviewDialog::refreshCoverageLabels() {
  const auto d=m->report["diagnostics"].toObject();
  QSignalBlocker layers(m->coverage),regions(m->region);
  const auto current=m->coverage->currentData();
  const int index=m->region->currentIndex();
  m->coverage->clear();
  m->coverage->addItem(text(AppLanguage::source("稀疏预览")),QStringLiteral("normal"));
  if (d["coverage"].isObject())
    m->coverage->addItem(text(AppLanguage::source("连接点覆盖")),QStringLiteral("coverage"));
  if (d["surface"].isObject())
    m->coverage->addItem(text(AppLanguage::source("模型可见度（估算）")),QStringLiteral("surface"));
  m->coverage->setCurrentIndex(std::max(0,m->coverage->findData(current)));
  m->coverage->setAccessibleName(text(AppLanguage::source("覆盖图层")));
  m->region->setAccessibleName(text(AppLanguage::source("低覆盖区域")));
  const auto key=m->coverage->currentData().toString();
  const auto heat=d[key].toObject();
  const auto areas=heat["regions"].toArray();
  m->region->clear();
  m->region->addItem(text(AppLanguage::source("返回总览")));
  for (const auto &value:areas) {
    const auto area=value.toObject();
    m->region->addItem(text(AppLanguage::source("区域 %1 · %2 点 · 最少 %3 视图"))
        .arg(m->region->count()).arg(area["count"].toInt()).arg(area["minimum"].toInt()),area);
  }
  if (index>0 && index<m->region->count()) m->region->setCurrentIndex(index);
  m->region->setVisible(!areas.isEmpty());
  m->legend->setVisible(!heat.isEmpty());
  m->image->setVisible(heat.isEmpty());
  m->coverage->setToolTip(heat.isEmpty() ? text(AppLanguage::source("仅在有有效轨迹或可核实的模型与相机时显示覆盖图。")) : QString());
  if (heat.isEmpty()) return;

  const auto histogram=heat["histogram"].toArray();
  QStringList labels;
  labels << text(AppLanguage::source("少于 3 视图：%1 / %2 点 · 显示 %3 点"))
            .arg(count(heat["weak"]),count(heat["total"])).arg(heat["samples"].toArray().size());
  if (histogram.size()==6)
    labels << text(AppLanguage::source("紫 0：%1 · 橙 1–2：%2 · 绿 3–4：%3 · 蓝 5+：%4"))
              .arg(histogram[0].toInt()).arg(histogram[1].toInt()+histogram[2].toInt())
              .arg(histogram[3].toInt()+histogram[4].toInt()).arg(histogram[5].toInt());
  if (key=="surface")
    labels << text(AppLanguage::source("迭代 %1 · 从 %2 个高斯中心抽样估算，不是实测表面。"))
                  .arg(count(heat["iteration"]),count(heat["inputCount"]));
  m->legend->setText(labels.join(QLatin1Char('\n')));
}

void ReconstructionReviewDialog::showCoverage() {
  if (m->pending || m->expired) return;
  if (stale()) {invalidate(); return;}
  {QSignalBlocker blocker(m->region);m->region->clear();}
  refreshCoverageLabels();
  auto preview=m->report;
  const auto field=m->coverage->currentData().toString();
  const auto heat=preview["diagnostics"].toObject()[field].toObject();
  if (!heat.isEmpty()) {
    QJsonArray positions,counts;
    for (const auto &sample:heat["samples"].toArray()) {
      const auto p=sample.toArray();
      if(p.size()!=4) {invalidate();return;}
      positions.append(QJsonArray{p[0],p[1],p[2]});
      counts.append(p[3]);
    }
    preview.insert("points",positions);
    preview.insert("reviewSupport",counts);
  }
  m->viewport->setEnabled(m->viewport->setReconstructionReviewData(preview));
  m->viewport->setCameraPhotoReview(m->report);
  m->viewport->setShowCameras(heat.isEmpty());
  m->showPhotos->setEnabled(heat.isEmpty() && m->viewport->isEnabled() && !m->photoRefs.isEmpty());
  selectCurrent(false);
}

void ReconstructionReviewDialog::focusRegion() {
  if (m->pending || m->expired || !m->viewport->isEnabled()) return;
  if (stale()) {invalidate();return;}
  if (m->region->currentIndex()<=0) {
    m->viewport->restoreSourceCameraView();
    m->viewport->resetCamera();
  } else {
    (void)m->viewport->focusReviewRegion(m->region->currentData().toJsonObject());
  }
}

void ReconstructionReviewDialog::chooseReport() {
  if (m->pending || m->expired || m->report.isEmpty()) return;
  if (stale()) {invalidate();return;}
  auto *dialog=new QFileDialog(this,text(AppLanguage::source("导出质检报告…")));
  dialog->setObjectName(QStringLiteral("reviewReportChooser"));
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setOption(QFileDialog::DontUseNativeDialog);
  dialog->setAcceptMode(QFileDialog::AcceptSave);
  dialog->setDefaultSuffix(QStringLiteral("json"));
  dialog->setNameFilter(QStringLiteral("JSON (*.json)"));
  dialog->selectFile(QStringLiteral("reconstruction-quality.json"));
  connect(dialog,&QFileDialog::fileSelected,this,[this](const QString &path) {
    if (m->pending || m->expired || path.isEmpty()) return;
    if (stale()) {invalidate();return;}
    m->exportPath=path;
    request(m->report["selectedGroup"].toString(),QStringLiteral("export"));
  });
  dialog->open();
}

void ReconstructionReviewDialog::exportReport() {
  const auto path=std::exchange(m->exportPath,QString());
  m->resultMessage=AppLanguage::source("未保存。请在数据集和模型目录外选择新的 JSON 文件名。");
  const QFileInfo file(path);
  const QString folder=file.dir().canonicalPath();
  if (folder.isEmpty() || file.exists() || file.isSymLink() ||
      file.suffix().compare("json",Qt::CaseInsensitive)!=0 || stale()) return;
  for (const auto &root:{m->report["dataset"].toString(), m->modelDirectory}) {
    if (root.isEmpty()) continue;
    const auto r=QDir(root).canonicalPath();
    if (r.isEmpty() || folder.compare(r,Qt::CaseInsensitive)==0 ||
        folder.startsWith(r+QLatin1Char('/'),Qt::CaseInsensitive)) return;
  }
  // Export the inspection, not absolute paths, EXIF, raw images, camera poses
  // or the current filtered/sorted UI. Labels supplement stable reason codes.
  QJsonArray rows;
  for (const auto &value:m->report["rows"].toArray()) {
    const auto row=value.toObject();
    QJsonObject safe;
    for (const auto *k:{"name","imageId","status","registered","training","split","quality","perImageError"})
      if (row.contains(k)) safe.insert(k,row[k]);
    rows.append(safe);
  }
  const auto risk=m->report["diagnostics"].toObject()["risk"].toObject();
  QJsonObject receipt{{"schema","gsw.reconstruction_diagnostics_export/1"},
      {"identity",m->report["identity"]},{"sourceKind",m->report["sourceKind"]},
      {"selectedGroup",m->report["selectedGroup"]},{"actualTrainingGroup",m->report["actualTrainingGroup"]},
      {"diagnostics",m->report["diagnostics"]},{"rows",rows},{"language",AppLanguage::current()},
      {"summary",diagnostic::brief(risk)},{"recommendations",QJsonArray::fromStringList(diagnostic::descriptions(risk["actions"]))}};
  for (const auto *k:{"originalCount","registeredCount","unregisteredCount","trainingCount","trainingStatus"})
    receipt.insert(k,m->report[k]);
  const QByteArray bytes=QJsonDocument(receipt).toJson(QJsonDocument::Indented);
  QTemporaryFile temp(QDir(folder).filePath(QStringLiteral(".gsw-review-XXXXXX")));
  if (!temp.open() || temp.write(bytes)!=bytes.size() || !temp.flush()) return;
  temp.close();
  if (!temp.rename(path)) return;
  temp.setAutoRemove(false);
  m->resultMessage=AppLanguage::source("已导出全部照片的质检报告。");
}

void ReconstructionReviewDialog::selectCurrent(bool refreshImage) {
  const auto index=m->proxy->mapToSource(m->table->currentIndex());const auto row=index.isValid()?m->model->item(index.row(),0)->data(Qt::UserRole).toJsonObject():QJsonObject();
  const bool valid=!m->pending&&!m->expired&&!row.isEmpty();
  m->locate->setEnabled(valid&&m->viewport->isEnabled()&&row.value(QStringLiteral("pose")).isObject());
  m->photo->setEnabled(valid&&m->photoRefs.contains(row.value(QStringLiteral("id")).toString()));
  m->details->setText(row.isEmpty()?QString():text(AppLanguage::source("照片：%1\n%2\n定位：%3\n位姿/路径诊断（原始标识）：%4"))
      .arg(row.value(QStringLiteral("name")).toString(),stateText(row.value(QStringLiteral("status")).toString()),m->locate->isEnabled()?text(AppLanguage::source("在本分组独立预览中定位")):text(AppLanguage::source("无已验证位姿或坐标关系，不能定位")),row.value(QStringLiteral("poseReason")).toString()));
  if (valid) {
    const auto q=row["quality"].toObject();
    const auto flags=diagnostic::descriptions(q["flags"]);
    if (!flags.isEmpty()) m->details->setText(m->details->text()+QLatin1Char('\n')+flags.join(QStringLiteral(" / ")));
    if (q["rejected"].toInt()>0)
      m->details->setText(m->details->text()+QLatin1Char('\n')+
          text(AppLanguage::source("已排除无效观测：%1")).arg(q["rejected"].toInt()));
  }
  if (!refreshImage) return;
  if(m->photo->isEnabled())loadImage(false);
  else {
    ++m->imageGeneration;
    m->imageEpoch->store(m->imageGeneration);
    m->imagePool->clear();
    m->image->clear();
  }
}
void ReconstructionReviewDialog::locate(){if(!m->locate->isEnabled())return;if(stale()){invalidate();return;}const auto row=m->proxy->index(m->table->currentIndex().row(),0).data(Qt::UserRole).toJsonObject();m->viewport->beginReviewNavigation();request(m->report.value(QStringLiteral("selectedGroup")).toString(),QStringLiteral("locate"),row.value(QStringLiteral("id")).toString());}
void ReconstructionReviewDialog::loadImage(bool fullSize) {
  if(m->expired||m->pending)return;
  const auto row=m->proxy->index(m->table->currentIndex().row(),0).data(Qt::UserRole).toJsonObject();
  const auto ref=m->photoRefs.value(row.value(QStringLiteral("id")).toString());
  const auto relative=ref.relativePath;if(relative.isEmpty())return;
  m->image->clear();
  const auto generation=++m->imageGeneration;const auto epoch=m->imageEpoch;epoch->store(generation);m->imagePool->clear();auto *watcher=new QFutureWatcher<QImage>(this);
  connect(watcher,&QFutureWatcher<QImage>::finished,this,[this,watcher,generation,fullSize,relative]{watcher->deleteLater();if(generation!=m->imageGeneration||m->expired||!isVisible())return;
    const auto image=watcher->future().resultCount()>0?watcher->result():QImage();
    if(image.isNull()){m->image->setText(text(AppLanguage::source("原图不可读、已变化或超过预览预算。")));return;}
    if(!fullSize){m->image->setPixmap(QPixmap::fromImage(image));return;}
    QDialog viewer(this);viewer.setObjectName(QStringLiteral("reviewOriginalImageDialog"));viewer.setProperty("reviewOriginalPath",relative);viewer.setWindowTitle(relative);auto *layout=new QVBoxLayout(&viewer);auto *label=new QLabel(&viewer);label->setObjectName(QStringLiteral("reviewOriginalImagePixels"));label->setPixmap(QPixmap::fromImage(image));label->setAlignment(Qt::AlignCenter);layout->addWidget(label);viewer.resize(image.size().boundedTo(QSize(1280,900)));viewer.exec();
  });
  watcher->setFuture(QtConcurrent::run(m->imagePool,[ref,fullSize,epoch,generation]{
    return readCameraPhoto(ref,fullSize?QSize(1280,900):QSize(240,160),
        [epoch,generation]{return epoch->load()!=generation;}).pixels;
  }));
}
}
