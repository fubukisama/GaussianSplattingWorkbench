#include "MainWindow.h"
#include "AppLanguage.h"
#include "TextPointImport.h"
#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QProgressDialog>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStatusBar>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent>
#include <atomic>

namespace gsw {
namespace {
using namespace textpoints;
class ColumnDialog final:public QDialog {
  static constexpr int intensityFlagBox=cc_ascii::Roles;
  static constexpr int colorFlagBox=cc_ascii::Roles+1;
public:
  explicit ColumnDialog(Preview initial,QWidget *parent):QDialog(parent),preview(std::move(initial)){
    setObjectName(QStringLiteral("textPointColumnDialog"));
    AppLanguage::bind(this,"windowTitle",AppLanguage::source("文本点云列映射"));
    auto *layout=new QVBoxLayout(this);
    auto *name=new QLabel(QFileInfo(preview.source).fileName(),this);name->setTextFormat(Qt::PlainText);name->setWordWrap(true);layout->addWidget(name);
    auto *guide=AppLanguage::text(new QLabel(this),AppLanguage::source("指定 X、Y、Z。颜色和强度可省略；未选择的列不写入工作副本，原文件不变。"));
    guide->setWordWrap(true);layout->addWidget(guide);
    auto *format=new QGridLayout;layout->addLayout(format);
    const auto choice=[&](const char *id,const char *title,int j){
      auto *c=new QComboBox(this);c->setObjectName(QString::fromLatin1(id));
      auto *l=AppLanguage::text(new QLabel(this),title);l->setBuddy(c);AppLanguage::bind(c,"accessibleName",title);
      format->addWidget(l,0,j);format->addWidget(c,1,j);return c;};
    const auto add=[](QComboBox *c,const char *s,int v){c->addItem({},v);AppLanguage::bindComboItem(c,c->count()-1,s);};
    delimiter=choice("textPointDelimiter",AppLanguage::source("分隔符"),0);
    add(delimiter,AppLanguage::source("自动检测"),int(Delimiter::Auto));
    add(delimiter,AppLanguage::source("空白字符"),int(Delimiter::Space));
    add(delimiter,AppLanguage::source("制表符"),int(Delimiter::Tab));
    add(delimiter,AppLanguage::source("逗号"),int(Delimiter::Comma));
    add(delimiter,AppLanguage::source("分号"),int(Delimiter::Semicolon));
    header=choice("textPointHeader",AppLanguage::source("表头"),1);
    add(header,AppLanguage::source("自动检测"),int(Header::Auto));add(header,AppLanguage::source("首个数据行是表头"),int(Header::First));
    add(header,AppLanguage::source("无表头"),int(Header::None));
    auto *skipLabel=AppLanguage::text(new QLabel(this),AppLanguage::source("跳过前置行"));skip=new QSpinBox(this);
    skip->setObjectName(QStringLiteral("textPointSkip"));skip->setRange(0,4096);skipLabel->setBuddy(skip);format->addWidget(skipLabel,0,2);format->addWidget(skip,1,2);
    color=choice("textPointColorScale",AppLanguage::source("RGB 数值范围"),3);
    add(color,AppLanguage::source("8 位整数（0–255）"),int(ColorScale::Byte));
    add(color,AppLanguage::source("归一化（0–1）"),int(ColorScale::Unit));
    add(color,AppLanguage::source("16 位整数（0–65535）"),int(ColorScale::Word));
    auto *mapLayout=new QGridLayout;layout->addLayout(mapLayout);
    const std::array<const char*,colorFlagBox+1> titles{AppLanguage::source("X 坐标"),AppLanguage::source("Y 坐标"),AppLanguage::source("Z 坐标"),
      AppLanguage::source("红色通道"),AppLanguage::source("绿色通道"),AppLanguage::source("蓝色通道"),AppLanguage::source("强度"),
      AppLanguage::source("强度标志（1 有效，0 无效）"),AppLanguage::source("颜色标志（1 有效，0 无效）")};
    const std::array<const char*,colorFlagBox+1> ids{"textMapX","textMapY","textMapZ","textMapR","textMapG","textMapB","textMapIntensity","textMapIntensityValidity","textMapColorValidity"};
    for(int k=0;k<=colorFlagBox;++k){
      auto *c=boxes[k]=new QComboBox(this);c->setObjectName(QString::fromLatin1(ids[k]));
      c->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);c->setMinimumContentsLength(7);
      auto *l=AppLanguage::text(new QLabel(this),titles[k]);l->setBuddy(c);AppLanguage::bind(c,"accessibleName",titles[k]);
      const int pos=k%3,row=2*(k/3);
      mapLayout->addWidget(l,row,pos);mapLayout->addWidget(c,row+1,pos);
      connect(c,&QComboBox::currentIndexChanged,this,[this]{validate();});
    }
    AppLanguage::bind(boxes[intensityFlagBox],"toolTip",AppLanguage::source("仅当来源明确规定 1 有效、0 无效时选择。无效的强度不计入统计。"));
    AppLanguage::bind(boxes[colorFlagBox],"toolTip",AppLanguage::source("仅当来源明确规定 1 有效、0 无效时选择。无效颜色以中性灰显示，原始颜色分量保留。"));
    table=new QTableWidget(this);table->setObjectName(QStringLiteral("textPointPreview"));table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionMode(QAbstractItemView::NoSelection);table->setAlternatingRowColors(true);
    table->horizontalHeader()->setDefaultSectionSize(112);layout->addWidget(table,1);
    status=new QLabel(this);status->setObjectName(QStringLiteral("textPointMappingStatus"));status->setTextFormat(Qt::PlainText);status->setWordWrap(true);layout->addWidget(status);
    buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,this);
    AppLanguage::bind(buttons->button(QDialogButtonBox::Ok),"text",AppLanguage::source("导入点云"));
    layout->addWidget(buttons);connect(buttons,&QDialogButtonBox::accepted,this,&QDialog::accept);connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
    const auto inspectAgain=[this]{Options o{Delimiter(delimiter->currentData().toInt()),Header(header->currentData().toInt()),skip->value()};
      preview=inspect(preview.source,o);populate(preview.suggested);};
    connect(delimiter,&QComboBox::currentIndexChanged,this,inspectAgain);connect(header,&QComboBox::currentIndexChanged,this,inspectAgain);
    connect(skip,&QSpinBox::valueChanged,this,inspectAgain);connect(color,&QComboBox::currentIndexChanged,this,[this]{validate();});
    AppLanguage::onChanged(this,[this]{
      const auto current=mapping();
      if(!preview.error.isEmpty())preview=inspect(preview.source,preview.options);
      populate(current);
    });
    populate(preview.suggested);resize(760,530);
  }
  Mapping mapping() const {
    Mapping m;
    for(int i=0;i<cc_ascii::Roles;++i)m.col[i]=boxes[i]->currentData().toInt();
    m.intensityValidityColumn=boxes[intensityFlagBox]->currentData().toInt();
    m.colorValidityColumn=boxes[colorFlagBox]->currentData().toInt();
    m.color=ColorScale(color->currentData().toInt());
    return m;
  }
  Preview preview;
private:
  void populate(Mapping m){
    updating=true;QStringList names;
    for(int i=0;i<preview.width;++i){const auto value=preview.names.value(i);
      names<< (value.isEmpty()?QCoreApplication::translate("Workbench","第 %1 列").arg(i+1):
        QCoreApplication::translate("Workbench","%1：%2").arg(i+1).arg(value.left(100)));}
    const auto selected=m.allColumns();
    for(int k=0;k<=colorFlagBox;++k){auto *c=boxes[k];QSignalBlocker guard(c);c->clear();
      c->addItem(QCoreApplication::translate("Workbench","不选取"),-1);
      for(int i=0;i<names.size();++i)c->addItem(names[i],i);
      c->setCurrentIndex(std::max(0,c->findData(selected[k])));}
    color->setCurrentIndex(color->findData(int(m.color)));
    table->clear();table->setColumnCount(int(names.size()));table->setRowCount(int(preview.rows.size()));
    table->setHorizontalHeaderLabels(names);
    for(int i=0;i<preview.rows.size();++i){table->setVerticalHeaderItem(i,new QTableWidgetItem(QString::number(preview.lineNumbers[i])));
      for(int j=0;j<preview.rows[i].size()&&j<names.size();++j)table->setItem(i,j,new QTableWidgetItem(preview.rows[i][j].left(240)));}
    updating=false;validate();
  }
  void validate(){
    if(updating||!buttons)return;
    const auto m=mapping();const QString error=mappingError(preview,m);
    color->setEnabled(m.col[cc_ascii::Red]>=0||m.col[cc_ascii::Green]>=0||m.col[cc_ascii::Blue]>=0);
    status->setText(error.isEmpty()?QCoreApplication::translate("Workbench","预览 %1 行、%2 列。导入时将校验整个文件。").arg(preview.rows.size()).arg(preview.width):error);
    buttons->button(QDialogButtonBox::Ok)->setEnabled(error.isEmpty());
  }
  std::array<QComboBox*,colorFlagBox+1> boxes{};QComboBox *delimiter=nullptr,*header=nullptr,*color=nullptr;QSpinBox *skip=nullptr;
  QTableWidget *table=nullptr;QLabel *status=nullptr;QDialogButtonBox *buttons=nullptr;bool updating=false;
};
}

void MainWindow::chooseTextPointColumns(){
  if(mPointImportActive||mProcessSupervisor.isRunning()||!ensureProjectRecoveryReady()||
     !ensureProjectForDataAction(QCoreApplication::translate("Workbench","导入文本点云（自选列）")))return;
  const auto path=QFileDialog::getOpenFileName(this,QCoreApplication::translate("Workbench","导入文本点云（自选列）"),mWorkspace.rootPath(),
      QCoreApplication::translate("Workbench","文本点云 (*.xyz *.csv)"));
  if(!path.isEmpty())importSceneFile(path,SceneImportMode::Ask,true);
}

bool MainWindow::importTextPointFile(const QString &path,bool append,bool forceMapping){
  using namespace textpoints;
  QScopedValueRollback<bool> busy(mPointImportActive,true);
  const auto root=mWorkspace.rootPath();
  if(!QFileInfo(path).isReadable()){showError(QCoreApplication::translate("Workbench","无法导入文本点云"),QCoreApplication::translate("Workbench","无法读取文本点云文件。"));return false;}
  Preview preview=inspect(path);Mapping map=preview.suggested;
  const bool direct=!forceMapping&&preview.standard&&mappingError(preview,map).isEmpty();
  if(!direct){
    ColumnDialog columns(std::move(preview),this);
    if(columns.exec()!=QDialog::Accepted)return false;
    map=columns.mapping();preview=std::move(columns.preview);
  }
  std::atomic_bool cancelled{false};std::atomic_int percent{0};
  QProgressDialog progress(this);progress.setObjectName(QStringLiteral("textPointImportProgress"));
  progress.setWindowModality(Qt::WindowModal);progress.setRange(0,100);progress.setAutoClose(false);progress.setAutoReset(false);progress.setMinimumDuration(0);
  AppLanguage::bind(&progress,"windowTitle",AppLanguage::source("导入文本点云"));
  AppLanguage::bind(&progress,"labelText",AppLanguage::source("正在校验所选列并读取完整点云…"));
  connect(&progress,&QProgressDialog::canceled,this,[&]{cancelled=true;});
  QFutureWatcher<Result> watcher;QEventLoop loop;QTimer timer;
  connect(&watcher,&QFutureWatcher<Result>::finished,&loop,&QEventLoop::quit);
  connect(&timer,&QTimer::timeout,&progress,[&]{progress.setValue(percent.load());});
  watcher.setFuture(QtConcurrent::run([preview=std::move(preview),map,root,&cancelled,&percent]{
    return convert(preview,map,root,[&](int v){percent=v;return !cancelled.load();});
  }));
  timer.start(60);progress.show();if(!watcher.isFinished())loop.exec();timer.stop();progress.hide();
  auto result=watcher.result();if(cancelled||result.cancelled||progress.wasCanceled())return false;
  if(!result.stage){showError(QCoreApplication::translate("Workbench","无法导入文本点云"),result.error);return false;}
  if(mWorkspace.rootPath()!=root||mProcessSupervisor.isRunning()||(!append&&!confirmDiscardSceneEdits()))return false;
  QString err;if(!mWorkspace.adoptTextPointCloud(result.path,result.metadata,append,!(append&&mViewport->hasUnsavedSceneEdits()),&err)){
    showError(QCoreApplication::translate("Workbench","无法导入文本点云"),err);return false;}
  result.stage->setAutoRemove(false);
  appendTaskEvent(QCoreApplication::translate("Workbench","已导入 %1：%2 个点，源文件未修改。")
      .arg(QFileInfo(path).fileName()).arg(result.metadata.value("pointCount").toInteger()));
  if(direct)statusBar()->showMessage(QCoreApplication::translate("Workbench","已按 X Y Z R G B 读取。若列顺序不同，请使用“导入文本点云（自选列）”。"),9000);
  return true;
}
} // namespace gsw
