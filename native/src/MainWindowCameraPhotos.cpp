#include "MainWindow.h"

#include "AppLanguage.h"
#include "WorkbenchIcons.h"

#include <QAction>
#include <QActionGroup>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDockWidget>
#include <QDir>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QLabel>
#include <QKeySequence>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QScopeGuard>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QThreadPool>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <shlobj.h>
#endif

#include <utility>

namespace gsw {
namespace {

bool openPhotoLocation(const QString &file) {
#ifdef Q_OS_WIN
  const HRESULT apartment = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
  if (FAILED(apartment)) return false;
  const auto closeApartment = qScopeGuard([] { CoUninitialize(); });
  const QString path = QDir::toNativeSeparators(file);
  PIDLIST_ABSOLUTE item = nullptr;
  SFGAOF attributes = 0;
  const HRESULT parsed = SHParseDisplayName(reinterpret_cast<LPCWSTR>(path.utf16()), nullptr, &item,
      SFGAO_FILESYSTEM | SFGAO_FOLDER | SFGAO_LINK, &attributes);
  const auto freeItem = qScopeGuard([item] { CoTaskMemFree(item); });
  if (FAILED(parsed) || !item || !(attributes & SFGAO_FILESYSTEM) ||
      (attributes & (SFGAO_FOLDER | SFGAO_LINK))) return false;
  // Zero child items means select the exact file passed as the absolute PIDL.
  return SHOpenFolderAndSelectItems(item, 0, nullptr, 0) == S_OK;
#else
  return QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(file).absolutePath()));
#endif
}

struct PhotoLocationResult final {
  CameraPhotoStatus status = CameraPhotoStatus::Unlinked;
  bool opened = false;
};

class CameraPhotoPreview final : public QLabel {
public:
  explicit CameraPhotoPreview(QWidget *parent) : QLabel(parent) {
    // The dock owns the available space, not the dimensions of the decoded
    // thumbnail or original. The scroll area can always shrink this label.
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
  }

protected:
  void paintEvent(QPaintEvent *event) override {
    QFrame::paintEvent(event);
    const QPixmap photo = pixmap();
    const QRectF area(contentsRect());
    if (photo.isNull() || area.isEmpty()) return;

    const QSizeF original = photo.deviceIndependentSize();
    const QSizeF fit = original.scaled(area.size(), Qt::KeepAspectRatio).boundedTo(original);
    const QRectF target(area.x() + (area.width() - fit.width()) / 2,
                        area.y() + (area.height() - fit.height()) / 2,
                        fit.width(), fit.height());
    QPainter painter(this);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawPixmap(target, photo, QRectF(photo.rect()));
  }
};

} // namespace

void MainWindow::addCalibratedPhotoMenu(QMenu *cameraMenu) {
  auto *menu = AppLanguage::text(cameraMenu->addMenu(QString()), AppLanguage::source("照片叠加"), "title");
  menu->setObjectName(QStringLiteral("calibratedPhotoMenu"));
  const auto add = [menu](const char *name, const char *label) {
    auto *action = AppLanguage::text(menu->addAction(QString()), label);
    action->setObjectName(QString::fromLatin1(name));
    action->setCheckable(true);
    return action;
  };
  mShowCalibratedPhotoAction = add("showCalibratedPhotoAction", AppLanguage::source("显示标定照片"));
  mShowCalibratedPhotoAction->setEnabled(mViewport->cameraCount() > 0);
  mShowCalibratedPhotoAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+I")));
  mShowCalibratedPhotoAction->setShortcutContext(Qt::WindowShortcut);
  mShowCalibratedPhotoAction->setAutoRepeat(false);
  mShowCalibratedPhotoAction->setProperty("gswWorkbenchIconId",static_cast<int>(WorkbenchIconId::Image));
  mShowCalibratedPhotoAction->setIcon(workbenchIcon(WorkbenchIconId::Image,palette()));
  AppLanguage::bind(mShowCalibratedPhotoAction,"iconText",AppLanguage::source("显示照片"));
  AppLanguage::bind(mShowCalibratedPhotoAction, "toolTip", AppLanguage::source("显示照片（Ctrl+Shift+I）\n单击开关照片；箭头选择显示方式。严格表面投影没有重合时仅在一旁预览，不移动视角。"));
  addAction(mShowCalibratedPhotoAction);
  menu->addSeparator();
  auto *registered = add("calibratedPhotoRegisteredAction", AppLanguage::source("照片贴合与背景延展"));
  auto *depthOnly = add("calibratedPhotoDepthOnlyAction", AppLanguage::source("照片贴合表面"));
  auto *sheet = add("calibratedPhotoSheetAction", AppLanguage::source("场景照片（随视角倾斜）"));
  auto *surface = add("calibratedPhotoSurfaceAction", AppLanguage::source("照片空间配准"));
  auto *whole = add("calibratedPhotoWholeReferenceAction", AppLanguage::source("整张场景参考照片"));
  auto *strict = add("calibratedPhotoStrictSurfaceAction", AppLanguage::source("严格表面投影"));
  AppLanguage::bind(registered, "toolTip", AppLanguage::source("优先显示标定照片，背景随视角变形。边界外的高斯暂时隐藏，关闭叠加后恢复。深度不可靠时保留模型。仅供查看，不用于测量。"));
  AppLanguage::bind(depthOnly, "toolTip", AppLanguage::source("自由观察时，照片贴合可见表面，没有可靠深度的地方保留模型。定位相机后显示对应的完整标定照片。仅供查看，不用于测量。"));
  AppLanguage::bind(sheet, "toolTip", AppLanguage::source("在模型附近显示完整照片，随视角倾斜，不按模型深度裁切。仅供查看，不用于测量。"));
  AppLanguage::bind(surface, "toolTip", AppLanguage::source("自由旋转模型，照片随视角投影。切换照片不改变视角或缩放；只有“定位相机”才进入拍摄视角。无法投影时在一旁预览。"));
  AppLanguage::bind(whole, "toolTip", AppLanguage::source("按原比例居中显示整张标定照片，独立于模型。要与模型对齐，请选择照片空间配准。"));
  AppLanguage::bind(strict, "toolTip", AppLanguage::source("只在两种视角均可见且有可靠深度的位置叠加照片。没有重合时仅在一旁预览，不改变视角。"));
  auto *modes = new QActionGroup(menu);
  modes->addAction(registered);
  modes->addAction(depthOnly);
  modes->addAction(sheet);
  modes->addAction(surface);
  modes->addAction(whole);
  modes->addAction(strict);
  registered->setChecked(true);
  connect(modes, &QActionGroup::triggered, menu, [this,strict,whole,surface,sheet,depthOnly](QAction *action) {
    using Mode = NativeViewport::PhotoMode;
    mViewport->setPhotoMode(action == strict ? Mode::Strict :
                            action == depthOnly ? Mode::DepthOnly :
                            action == sheet ? Mode::Sheet :
                            action == surface ? Mode::Surface :
                            action == whole ? Mode::Whole : Mode::Registered);
  });
  auto *navigation = AppLanguage::text(menu->addMenu(QString()), AppLanguage::source("配准视图导航"), "title");
  navigation->setObjectName(QStringLiteral("photoNavigationMenu"));
  auto *freeOrbit = AppLanguage::text(navigation->addAction(QString()), AppLanguage::source("自由环绕"));
  freeOrbit->setObjectName(QStringLiteral("photoFreeOrbitNavigationAction"));
  auto *standard = AppLanguage::text(navigation->addAction(QString()), AppLanguage::source("竖直环绕"));
  standard->setObjectName(QStringLiteral("photoViewportNavigationAction"));
  auto *object = AppLanguage::text(navigation->addAction(QString()), AppLanguage::source("物体环绕"));
  auto *terrain = AppLanguage::text(navigation->addAction(QString()), AppLanguage::source("地形导航"));
  object->setObjectName(QStringLiteral("photoObjectNavigationAction"));
  terrain->setObjectName(QStringLiteral("photoTerrainNavigationAction"));
  auto *navigationModes = new QActionGroup(navigation);
  for (auto *choice : {freeOrbit,standard,object,terrain}) {
    choice->setCheckable(true);
    navigationModes->addAction(choice);
  }
  freeOrbit->setChecked(true);
  AppLanguage::bind(freeOrbit, "toolTip", AppLanguage::source("自由环绕：左键拖动可上下左右连续旋转 360°，越过顶部和底部不停顿。Alt+左键拖动彩色弧线可按轴旋转。"));
  AppLanguage::bind(standard, "toolTip", AppLanguage::source("左键拖动保持竖直环绕，Alt+左键拖动彩色弧线按轴旋转；Ctrl+左键或中/右键平移，Shift+左键或滚轮缩放；双击模型表面设置旋转中心。竖直方向由场景相机决定，不受照片开关或加载进度影响。"));
  AppLanguage::bind(object, "toolTip", AppLanguage::source("物体环绕：左键环绕，右键水平拖动使画面滚转，中键或 Ctrl+左键平移，滚轮缩放。"));
  AppLanguage::bind(terrain, "toolTip", AppLanguage::source("地形导航：左键环绕，右键水平转向，中键或 Ctrl+左键平移，滚轮缩放。"));
  connect(modes, &QActionGroup::triggered, navigation, [navigation,registered,depthOnly,sheet,surface](QAction *mode) {
    navigation->setEnabled(mode == registered || mode == depthOnly || mode == sheet || mode == surface);
  });
  connect(navigationModes,&QActionGroup::triggered,menu,[this,terrain,object,standard](QAction *choice) {
    using Navigation = NativeViewport::PhotoNavigation;
    mViewport->setPhotoNavigation(choice == terrain ? Navigation::Terrain :
                                  choice == standard ? Navigation::Upright :
                                  choice == object ? Navigation::Object : Navigation::Viewport);
  });
  menu->addSeparator();
  auto *front = add("calibratedPhotoFrontAction", AppLanguage::source("叠在模型前方"));
  auto *behind = add("calibratedPhotoBehindAction", AppLanguage::source("放在模型后方"));
  auto *layers = new QActionGroup(menu);
  layers->addAction(front);
  layers->addAction(behind);
  front->setChecked(true);
  connect(layers, &QActionGroup::triggered, menu, [this,front](QAction *action) {
    mViewport->setCalibratedPhotoInFront(action == front);
  });
  auto *lock = add("lockCalibratedPhotoAction", AppLanguage::source("锁定当前照片"));
  lock->setEnabled(false);
  AppLanguage::bind(lock, "toolTip", AppLanguage::source("只锁定当前叠加照片，仍可自由移动视角。"));
  connect(lock, &QAction::toggled, mViewport, &NativeViewport::setCalibratedPhotoLocked);
  connect(mViewport, &NativeViewport::calibratedPhotoLockChanged, lock, &QAction::setChecked);
  auto *opacity = AppLanguage::text(menu->addMenu(QString()), AppLanguage::source("叠加不透明度"), "title");
  auto *levels = new QActionGroup(opacity);
  for (const int percent : {25, 50, 75, 100}) {
    auto *action = opacity->addAction(QStringLiteral("%1%").arg(percent));
    action->setCheckable(true);
    action->setObjectName(QStringLiteral("calibratedPhotoOpacity%1Action").arg(percent));
    action->setData(percent);
    levels->addAction(action);
    action->setChecked(percent == mViewport->calibratedPhotoOpacity());
  }
  connect(levels, &QActionGroup::triggered, menu, [this](QAction *action) {
    mViewport->setCalibratedPhotoOpacity(action->data().toInt());
  });
  connect(mShowCalibratedPhotoAction, &QAction::toggled, menu, [this,lock](bool shown) {
    lock->setEnabled(shown);
    mViewport->setShowCalibratedPhoto(shown);
    mShowCalibratedPhotoAction->setEnabled(shown || mViewport->cameraCount() > 0);
    refreshCameraPhotoBinding();
  });
}

void MainWindow::createCameraPhotoDock() {
  mCameraPhotoCallbacks = new QObject(this);
  mCameraPhotoDock = new QDockWidget(this);
  mCameraPhotoDock->setObjectName(QStringLiteral("cameraPhotoDock"));
  AppLanguage::bind(mCameraPhotoDock, "windowTitle", AppLanguage::source("相机照片"));
  AppLanguage::bind(mCameraPhotoDock->toggleViewAction(), "text", AppLanguage::source("相机照片"));
  mCameraPhotoDock->toggleViewAction()->setObjectName(QStringLiteral("cameraPhotoListAction"));
  mCameraPhotoDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
  mCameraPhotoDock->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable);
  auto *body = new QWidget(mCameraPhotoDock);
  auto *layout = new QVBoxLayout(body);
  mCameraPhotosList = new QListWidget(body);
  mCameraPhotosList->setObjectName(QStringLiteral("cameraPhotosList"));
  mCameraPhotosList->setUniformItemSizes(true);
  AppLanguage::bind(mCameraPhotosList, "accessibleName", AppLanguage::source("相机照片"));
  AppLanguage::bind(mCameraPhotosList, "toolTip", AppLanguage::source(
      "显示照片时，列表随视角切换到当前叠加的照片。使用“锁定当前照片”可固定照片并自由环绕模型。"));
  layout->addWidget(mCameraPhotosList, 1);
  mCameraPhotoCaption = new QLabel(body);
  mCameraPhotoCaption->setWordWrap(true);
  mCameraPhotoCaption->setTextFormat(Qt::PlainText);
  mCameraPhotoCaption->setObjectName(QStringLiteral("cameraPhotoStatus"));
  layout->addWidget(mCameraPhotoCaption);
  auto *buttons = new QHBoxLayout;
  mCameraLocatePose = AppLanguage::text(new QPushButton(body), AppLanguage::source("定位相机"));
  mCameraLocatePose->setObjectName(QStringLiteral("cameraPhotoLocate"));
  buttons->addWidget(mCameraLocatePose);
  mCameraViewOriginal = AppLanguage::text(new QPushButton(body), AppLanguage::source("查看原图"));
  mCameraViewOriginal->setObjectName(QStringLiteral("cameraPhotoOriginal"));
  buttons->addWidget(mCameraViewOriginal);
  mCameraPhotoLocation = new QToolButton(body);
  mCameraPhotoLocation->setObjectName(QStringLiteral("cameraPhotoLocation"));
  mCameraPhotoLocation->setFocusPolicy(Qt::StrongFocus);
  mCameraPhotoLocation->setIcon(workbenchIcon(WorkbenchIconId::OpenProject, palette()));
  AppLanguage::bind(mCameraPhotoLocation, "toolTip", AppLanguage::source("打开照片位置"));
  AppLanguage::bind(mCameraPhotoLocation, "accessibleName", AppLanguage::source("打开照片位置"));
  buttons->addWidget(mCameraPhotoLocation);
  layout->addLayout(buttons);
  auto *scroll = new QScrollArea(body);
  mCameraPhotoImage = new CameraPhotoPreview(scroll);
  mCameraPhotoImage->setObjectName(QStringLiteral("cameraPhotoPixels"));
  mCameraPhotoImage->setAlignment(Qt::AlignCenter);
  scroll->setWidget(mCameraPhotoImage);
  scroll->setWidgetResizable(true);
  layout->addWidget(scroll, 2);
  mCameraPhotoDock->setWidget(body);
  addDockWidget(Qt::RightDockWidgetArea, mCameraPhotoDock);
  mCameraPhotoDock->hide();
  mCameraPhotoReadPool = new QThreadPool(this);
  mCameraPhotoReadPool->setMaxThreadCount(1);
  mCameraPhotoOriginalWatcher = new QFileSystemWatcher(this);
  connect(mCameraPhotoOriginalWatcher, &QFileSystemWatcher::fileChanged, mCameraPhotoCallbacks, [this](const QString &path) {
    const auto ref = mViewport->cameraPhotoReference(mCameraPhotoSelected);
    if (ref.relativePath.isEmpty() || QDir(ref.datasetRoot).filePath(ref.relativePath) != path) return;
    ++*mCameraPhotoViewEpoch;
    mCameraPhotoReadPool->clear();
    mCameraPhotoImage->clear();
    mCameraPhotoPending = false;
    mCameraPhotoStatus = QFileInfo(path).isFile() ? CameraPhotoStatus::Changed : CameraPhotoStatus::Missing;
    refreshCameraPhotoCaption();
  });

  connect(mViewport, &NativeViewport::cameraPhotoContextChanged, mCameraPhotoCallbacks, [this] {
    ++*mCameraPhotoViewEpoch;
    mCameraPhotoReadPool->clear();
    if (!mCameraPhotoOriginalWatcher->files().isEmpty())
      mCameraPhotoOriginalWatcher->removePaths(mCameraPhotoOriginalWatcher->files());
    mCameraPhotoImage->clear();
    mCameraPhotoPending = false;
    if (mCameraPhotoDock->isVisible()) rebuildCameraPhotoList();
  });
  connect(mCameraPhotoDock, &QDockWidget::visibilityChanged, mCameraPhotoCallbacks, [this](bool visible) {
    if (!visible) {
      ++*mCameraPhotoViewEpoch;
      mCameraPhotoReadPool->clear();
      if (!mCameraPhotoOriginalWatcher->files().isEmpty())
        mCameraPhotoOriginalWatcher->removePaths(mCameraPhotoOriginalWatcher->files());
      mCameraPhotoImage->clear();
      mCameraPhotoPending = false;
    }
    refreshCameraPhotoBinding();
    if (visible) rebuildCameraPhotoList();
  });
  // Following an overlay must not behave like clicking Locate Camera or
  // recursively request an old photo when its asynchronous preview finishes.
  connect(mViewport, &NativeViewport::overlayPhotoPresented, mCameraPhotoCallbacks, [this](qsizetype index) {
    if (mCameraPhotoSelected == index) return;
    mCameraPhotoSelected = index;
    if (!mCameraPhotoDock->isVisible()) return;
    const QSignalBlocker block(mCameraPhotosList);
    mCameraPhotosList->setCurrentRow(int(index));
    if (auto *item = mCameraPhotosList->currentItem()) mCameraPhotosList->scrollToItem(item);
    inspectCameraPhoto(index, false);
  });
  connect(mViewport, &NativeViewport::cameraCardActivated, mCameraPhotoCallbacks, [this](qsizetype index, bool original) {
    mCameraPhotoSelected = index;
    if (!original && !mCameraPhotoDock->isVisible()) return;
    if (original) mCameraPhotoDock->show();
    const QSignalBlocker block(mCameraPhotosList);
    mCameraPhotosList->setCurrentRow(int(index));
    if (auto *item = mCameraPhotosList->currentItem()) mCameraPhotosList->scrollToItem(item);
    inspectCameraPhoto(index, original);
  });
  connect(mCameraPhotosList, &QListWidget::currentRowChanged, mCameraPhotoCallbacks, [this](int row) {
    (void)mViewport->highlightCameraPhoto(row);
    inspectCameraPhoto(row, false);
  });
  const auto locate = [this] {
    if (mCameraPhotoSelected >= 0) (void)mViewport->setSourceCameraView(mCameraPhotoSelected);
  };
  connect(mCameraLocatePose, &QPushButton::clicked, mCameraPhotoCallbacks, locate);
  connect(mCameraPhotosList, &QListWidget::itemActivated, mCameraPhotoCallbacks, [locate](QListWidgetItem *) { locate(); });
  connect(mCameraViewOriginal, &QPushButton::clicked, mCameraPhotoCallbacks,
          [this] { inspectCameraPhoto(mCameraPhotoSelected, true); });
  connect(mCameraPhotoLocation, &QToolButton::clicked, mCameraPhotoCallbacks,
          [this] { revealCameraPhotoLocation(); });
  AppLanguage::onChanged(mCameraPhotoCallbacks, [this] {
    if (mCameraPhotoDock->isVisible()) {
      for (int i = 0; i < mCameraPhotosList->count(); ++i)
        if (mViewport->cameraPhotoName(i).isEmpty())
          mCameraPhotosList->item(i)->setText(QCoreApplication::translate("Workbench", "相机 %1").arg(i+1));
    }
    refreshCameraPhotoCaption();
  });
  refreshCameraPhotoCaption();
}

void MainWindow::stopCameraPhotoCallbacks() {
  ++*mCameraPhotoViewEpoch;
  // QWidget teardown can still emit dock visibility signals after the
  // MainWindow members used by those callbacks have been destroyed.
  delete std::exchange(mCameraPhotoCallbacks, nullptr);
  if (mCameraPhotoReadPool) mCameraPhotoReadPool->clear();
}

void MainWindow::rebuildCameraPhotoList() {
  const QSignalBlocker block(mCameraPhotosList);
  mCameraPhotosList->clear();
  for (qsizetype i = 0; i < mViewport->cameraCount(); ++i) {
    const auto name = mViewport->cameraPhotoName(i);
    mCameraPhotosList->addItem(name.isEmpty() ?
        QCoreApplication::translate("Workbench", "相机 %1").arg(i+1) : name);
  }
  if (mCameraPhotoSelected >= mViewport->cameraCount()) mCameraPhotoSelected = -1;
  mCameraPhotosList->setCurrentRow(int(mCameraPhotoSelected));
  if (mCameraPhotoSelected >= 0) (void)mViewport->highlightCameraPhoto(mCameraPhotoSelected);
  inspectCameraPhoto(mCameraPhotoSelected, false);
}

void MainWindow::refreshCameraPhotoCaption() {
  if (!mCameraPhotoCaption) return;
  const auto ref = mViewport->cameraPhotoReference(mCameraPhotoSelected);
  mCameraLocatePose->setEnabled(mCameraPhotoSelected >= 0 && mCameraPhotoSelected < mViewport->cameraCount());
  mCameraViewOriginal->setEnabled(!ref.relativePath.isEmpty() && !mCameraPhotoPending);
  mCameraPhotoLocation->setEnabled(!ref.relativePath.isEmpty() && !mCameraPhotoPending &&
      mCameraPhotoStatus == CameraPhotoStatus::Available && !mCameraPhotoImage->pixmap().isNull());
  QString caption;
  if (mCameraPhotoInspection || mCameraPhotoPending)
    caption = QCoreApplication::translate("Workbench", "正在核对对应照片…");
  else if (mCameraPhotoSelected < 0)
    caption = QCoreApplication::translate("Workbench", "选择相机以查看对应照片。");
  else {
    caption = ref.relativePath;
    const auto reason = cameraPhotoStatusText(ref.relativePath.isEmpty() ?
        CameraPhotoStatus::Unlinked : mCameraPhotoStatus);
    if (!reason.isEmpty()) caption += (caption.isEmpty() ? QString() : QStringLiteral("\n")) + reason;
    if (mCameraPhotoTaskOriginals && !ref.relativePath.isEmpty())
      caption += QLatin1Char('\n') + QCoreApplication::translate("Workbench",
          "已按此训练任务的数据集核对原图，不使用处理后的训练图。");
    else if (mCameraPhotoLegacy && !ref.relativePath.isEmpty())
      caption += QLatin1Char('\n') + QCoreApplication::translate("Workbench",
          "查看当前重建对应的原图；旧模型未保存训练时的图像校验。");
    else if (!ref.relativePath.isEmpty())
      caption += QLatin1Char('\n') + QCoreApplication::translate("Workbench",
          "按模型记录核对的标定数据集图像；可能不是未处理的相机原片。");
    if (mCameraPhotoLocationFailed && mCameraPhotoStatus == CameraPhotoStatus::Available)
      caption += QLatin1Char('\n') + QCoreApplication::translate("Workbench", "无法打开照片所在位置。");
  }
  mCameraPhotoCaption->setText(caption);
}

void MainWindow::inspectCameraPhoto(qsizetype index, const bool original) {
  mCameraPhotoSelected = index;
  const auto epoch = mCameraPhotoViewEpoch;
  const auto generation = ++*epoch;
  mCameraPhotoReadPool->clear();
  if (!mCameraPhotoOriginalWatcher->files().isEmpty())
    mCameraPhotoOriginalWatcher->removePaths(mCameraPhotoOriginalWatcher->files());
  mCameraPhotoImage->clear();
  mCameraPhotoPending = false;
  mCameraPhotoLocationFailed = false;
  const auto ref = mViewport->cameraPhotoReference(index);
  mCameraPhotoStatus = ref.relativePath.isEmpty() ? CameraPhotoStatus::Unlinked : CameraPhotoStatus::Available;
  if (ref.relativePath.isEmpty() || !mCameraPhotoDock->isVisible()) {
    refreshCameraPhotoCaption();
    return;
  }
  mCameraPhotoPending = true;
  refreshCameraPhotoCaption();
  auto *watcher = new QFutureWatcher<CameraPhotoRead>(this);
  connect(watcher, &QFutureWatcher<CameraPhotoRead>::finished, mCameraPhotoCallbacks, [this,watcher,generation,ref,index] {
    watcher->deleteLater();
    if (generation != mCameraPhotoViewEpoch->load() || ref != mViewport->cameraPhotoReference(index) ||
        !mCameraPhotoDock->isVisible()) return;
    mCameraPhotoPending = false;
    const auto result = watcher->future().resultCount() > 0 ? watcher->result() : CameraPhotoRead{};
    mCameraPhotoStatus = result.status;
    if (!result.pixels.isNull()) {
      const auto path = QDir(ref.datasetRoot).filePath(ref.relativePath);
      if (mCameraPhotoOriginalWatcher->addPath(path)) {
        mCameraPhotoImage->setPixmap(QPixmap::fromImage(result.pixels));
      } else {
        mCameraPhotoStatus = QFileInfo(path).isFile() ? CameraPhotoStatus::Unreadable : CameraPhotoStatus::Missing;
      }
    }
    refreshCameraPhotoCaption();
  });
  watcher->setFuture(QtConcurrent::run(mCameraPhotoReadPool, [ref,original,epoch,generation] {
    return readCameraPhoto(ref, original ? QSize(1280,900) : QSize(400,290),
        [epoch,generation] { return generation != epoch->load(); });
  }));
}

void MainWindow::revealCameraPhotoLocation() {
  const auto index = mCameraPhotoSelected;
  const auto ref = mViewport->cameraPhotoReference(index);
  if (!mCameraPhotoDock->isVisible() || !mCameraPhotoLocation->isEnabled() || ref.relativePath.isEmpty()) return;
  const auto epoch = mCameraPhotoViewEpoch;
  const auto generation = ++*epoch;
  mCameraPhotoPending = true;
  mCameraPhotoLocationFailed = false;
  refreshCameraPhotoCaption();
  auto *watcher = new QFutureWatcher<PhotoLocationResult>(this);
  connect(watcher, &QFutureWatcher<PhotoLocationResult>::finished, mCameraPhotoCallbacks,
      [this,watcher,generation,ref,index] {
        watcher->deleteLater();
        if (generation != mCameraPhotoViewEpoch->load() || index != mCameraPhotoSelected ||
            ref != mViewport->cameraPhotoReference(index) || !mCameraPhotoDock->isVisible()) return;
        mCameraPhotoPending = false;
        const auto result = watcher->future().resultCount() > 0 ? watcher->result() : PhotoLocationResult{};
        mCameraPhotoStatus = result.status;
        mCameraPhotoLocationFailed = result.status == CameraPhotoStatus::Available && !result.opened;
        if (result.status != CameraPhotoStatus::Available) mCameraPhotoImage->clear();
        refreshCameraPhotoCaption();
      });
  const auto opener = mPhotoLocationOpener ? mPhotoLocationOpener : PhotoLocationOpener(openPhotoLocation);
  watcher->setFuture(QtConcurrent::run(mCameraPhotoReadPool, [ref,epoch,generation,opener] {
    const auto stopped = [epoch,generation] { return generation != epoch->load(); };
    const auto verified = verifyCameraPhotoLocation(ref, stopped);
    return PhotoLocationResult{verified.status,
        verified.status == CameraPhotoStatus::Available && !verified.absolutePath.isEmpty() &&
        !stopped() && opener(verified.absolutePath)};
  }));
}

} // namespace gsw
