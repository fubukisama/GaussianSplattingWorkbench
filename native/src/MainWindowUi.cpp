#include "MainWindow.h"
#include "GlbImportRecord.h"

#include "AppLanguage.h"
#include "AppTheme.h"
#include "CameraMarkerSettings.h"
#include "CameraUndistortDialog.h"
#include "ColmapSupport.h"
#include "DescribedMenuAction.h"
#include "DepthPairDialog.h"
#include "LayerFinder.h"
#include "ManagedName.h"
#include "MultiItemList.h"
#include "NativeUpdateUi.h"
#include "ResourceBudgetDialog.h"
#include "TrainingMonitorWidget.h"
#include "ViewportGridDialog.h"
#include "WindowUi.h"
#include "WorkbenchIcons.h"
#include "WorkspaceDropPlan.h"
#include "ModelImportDialog.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFormLayout>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QMoveEvent>
#include <QPainter>
#include <QPersistentModelIndex>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QScopedValueRollback>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStatusBar>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextOption>
#include <QTime>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <QWindow>

#include <algorithm>
#include <functional>
#include <utility>

namespace gsw {
namespace {
constexpr int kDockLayoutStateVersion = 5;
constexpr int kWorkbenchTreeIconRole = Qt::UserRole + 20;

QMargins mainWindowFrameMargins(const QWidget &window) {
  QMargins margins = window.windowHandle() ? window.windowHandle()->frameMargins() : QMargins();
  if (margins.top() <= 0 && !window.isFullScreen())
    margins.setTop(std::max(24, window.style()->pixelMetric(QStyle::PM_TitleBarHeight, nullptr, &window)));
  return margins;
}

void centerWindowFrame(QWidget &window, const QRect &available) {
  const auto margins = mainWindowFrameMargins(window);
  const QSize decorated = window.size() + QSize(std::max(0, margins.left()) + std::max(0, margins.right()),
                                                std::max(0, margins.top()) + std::max(0, margins.bottom()));
  const QPoint desiredFrame = available.center() - QPoint(decorated.width() / 2, decorated.height() / 2);
  // Top-level position/frame conventions differ between platforms. Preserve
  // the actually observed offset rather than counting the title bar twice.
  const QPoint positionToFrame = window.pos() - window.frameGeometry().topLeft();
  window.move(desiredFrame + positionToFrame);
}

// Keep visibility clicks separate from selection, like Blender's Outliner.
// The underlying check-state remains available to keyboard and accessibility
// clients; the delegate presents it as an eye rather than another checkbox.
class SceneTreeWidget final : public QTreeWidget {
public:
  using QTreeWidget::QTreeWidget;
  std::function<void()> toggleSelectedVisibility;
  void revealLayer(const QModelIndex &index) {
    for (auto parent = index.parent(); parent.isValid(); parent = parent.parent()) expand(parent);
    mLocatedLayer = index;
    scrollTo(index, QAbstractItemView::PositionAtCenter);
    viewport()->update();
  }
  void selectAll() override {
    QItemSelection models;
    for (QTreeWidgetItemIterator it(this); *it; ++it) {
      const auto *item = *it;
      if (item->isHidden() || item->data(0, Qt::UserRole + 2).toString().isEmpty()) continue;
      const auto index = indexFromItem(item, 0);
      models.select(index, index);
    }
    selectionModel()->select(models, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
  }
protected:
  void drawRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
    QTreeWidget::drawRow(painter, option, index);
    if (index != mLocatedLayer) return;
    painter->save();
    painter->setPen(QPen(option.palette.highlight(), 2));
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(option.rect.adjusted(1, 1, -1, -1));
    painter->restore();
  }
  void keyPressEvent(QKeyEvent *event) override {
    clearLocation();
    if (event->key() == Qt::Key_Space && event->modifiers() == Qt::NoModifier && toggleSelectedVisibility) {
      if (!event->isAutoRepeat()) toggleSelectedVisibility();
      event->accept();
      return;
    }
    QTreeWidget::keyPressEvent(event);
  }
  void mousePressEvent(QMouseEvent *event) override {
    clearLocation();
    const QModelIndex index = indexAt(event->position().toPoint());
    if (event->button() == Qt::LeftButton && isVisibilityCell(index)) {
      mVisibilityPress = index;
      event->accept();
      return;
    }
    mVisibilityPress = QPersistentModelIndex();
    QTreeWidget::mousePressEvent(event);
  }
  void mouseReleaseEvent(QMouseEvent *event) override {
    if (event->button() == Qt::LeftButton && mVisibilityPress.isValid()) {
      const QModelIndex pressed = mVisibilityPress;
      mVisibilityPress = QPersistentModelIndex();
      if (pressed == indexAt(event->position().toPoint()) && isVisibilityCell(pressed))
        model()->setData(pressed, pressed.data(Qt::CheckStateRole).toInt() == Qt::Checked
            ? Qt::Unchecked : Qt::Checked, Qt::CheckStateRole);
      event->accept();
      return;
    }
    QTreeWidget::mouseReleaseEvent(event);
  }
  void mouseDoubleClickEvent(QMouseEvent *event) override {
    if (isVisibilityCell(indexAt(event->position().toPoint()))) {
      event->accept();
      return;
    }
    QTreeWidget::mouseDoubleClickEvent(event);
  }
private:
  static bool isVisibilityCell(const QModelIndex &index) {
    return index.isValid() && index.column() == 1 &&
        index.data(Qt::CheckStateRole).isValid() &&
        (!index.data(Qt::UserRole).isValid() || index.data(Qt::UserRole).toBool()) &&
        index.flags().testFlag(Qt::ItemIsEnabled);
  }
  void clearLocation() {
    if (!mLocatedLayer.isValid()) return;
    mLocatedLayer = QPersistentModelIndex();
    viewport()->update();
  }
  QPersistentModelIndex mLocatedLayer;
  QPersistentModelIndex mVisibilityPress;
};

class SceneVisibilityDelegate final : public QStyledItemDelegate {
public:
  using QStyledItemDelegate::QStyledItemDelegate;
  bool editorEvent(QEvent *event, QAbstractItemModel *model,
                   const QStyleOptionViewItem &option, const QModelIndex &index) override {
    if (index.data(Qt::UserRole).isValid() && !index.data(Qt::UserRole).toBool()) return true;
    return QStyledItemDelegate::editorEvent(event, model, option, index);
  }
  void paint(QPainter *painter, const QStyleOptionViewItem &option,
             const QModelIndex &index) const override {
    QStyleOptionViewItem background(option);
    initStyleOption(&background, index);
    background.features &= ~QStyleOptionViewItem::HasCheckIndicator;
    background.text.clear();
    const QWidget *widget = option.widget;
    (widget ? widget->style() : QApplication::style())->drawControl(
        QStyle::CE_ItemViewItem, &background, painter, widget);
    if (!index.data(Qt::CheckStateRole).isValid()) return;
    const bool visible = index.data(Qt::CheckStateRole).toInt() == Qt::Checked;
    const qreal edge = qMin(option.rect.width() - 10, option.rect.height() - 6);
    const QRectF icon(QPointF(option.rect.center()) - QPointF(edge / 2, edge / 2), QSizeF(edge, edge));
    const bool enabled = option.state.testFlag(QStyle::State_Enabled) &&
        (!index.data(Qt::UserRole).isValid() || index.data(Qt::UserRole).toBool());
    const QColor ink = option.palette.color(enabled
        ? QPalette::Active : QPalette::Disabled, QPalette::Text);
    paintWorkbenchIcon(*painter, WorkbenchIconId::VisibleOnly, icon, ink);
    if (!visible) {
      painter->save();
      painter->setRenderHint(QPainter::Antialiasing);
      painter->setPen(QPen(ink, qMax(1.3, edge / 12), Qt::SolidLine, Qt::RoundCap));
      painter->drawLine(icon.topLeft() + QPointF(1, 1), icon.bottomRight() - QPointF(1, 1));
      painter->restore();
    }
  }
};

void setWorkbenchActionIcon(QAction *action, const WorkbenchIconId id,
                            const QPalette &palette) {
  if (!action) return;
  action->setProperty("gswWorkbenchIconId", static_cast<int>(id));
  action->setIcon(workbenchIcon(id, palette));
}

// The preferred size always describes the fully labelled bar. Folding a
// caption must not move its own breakpoint or claim the space it freed.
class SceneToolBar final : public QToolBar {
public:
  using QToolBar::QToolBar;

  void setFoldOrder(QList<QAction *> actions) { mFoldOrder = std::move(actions); }

  QSize sizeHint() const override {
    auto size = QToolBar::sizeHint();
    for (auto *action : mFoldOrder) {
      auto *button = qobject_cast<QToolButton *>(widgetForAction(action));
      if (button && action->isVisible() && button->toolButtonStyle() == Qt::ToolButtonIconOnly)
        size.rwidth() += captionWidth(button);
    }
    return size;
  }

  bool fitCaptions(int &deficit) {
    bool compact = false;
    bool changed = false;
    for (auto *action : mFoldOrder) {
      auto *button = qobject_cast<QToolButton *>(widgetForAction(action));
      if (!button || !action->isVisible()) continue;
      const bool fold = deficit > 0;
      const auto style = fold ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon;
      if (button->toolButtonStyle() != style) {
        button->setToolButtonStyle(style);
        changed = true;
      }
      if (fold) {
        compact = true;
        deficit -= captionWidth(button);
      }
    }
    // An expanded toolbar may still be caching the narrow row. Invalidate
    // that measurement before assigning the available space to its peers.
    if (changed) layout()->invalidate();
    const int limit = compact ? QToolBar::sizeHint().width() : QWIDGETSIZE_MAX;
    if (maximumWidth() != limit) {
      setMaximumWidth(limit);
      changed = true;
    }
    if (changed) updateGeometry();
    return changed;
  }

private:
  static int captionWidth(const QToolButton *button) {
    const auto fm = button->fontMetrics();
    return fm.size(Qt::TextShowMnemonic, button->text()).width()
           + 2 * fm.horizontalAdvance(QLatin1Char(' ')) + 4;
  }
  QList<QAction *> mFoldOrder;
};

// The radius label and editor are one command. Qt can request a second
// representation in its overflow popup; it must edit the very same value.
class BrushRadiusAction final : public QWidgetAction {
public:
  explicit BrushRadiusAction(QSpinBox *editor, QToolBar *bar)
      : QWidgetAction(bar), mEditor(editor) {}

  QWidget *createWidget(QWidget *parent) override {
    auto *group = new QWidget(parent);
    group->setProperty("gswLayoutContainer", true);
    auto *row = new QHBoxLayout(group);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(4);
    auto *label = AppLanguage::text(new QLabel(group), AppLanguage::source("半径"));
    label->setObjectName(QStringLiteral("mutedLabel"));
    auto *spin = mEditor;
    if (parent != this->parent()) {
      spin = new QSpinBox(group);
      AppLanguage::bind(spin, "accessibleName", AppLanguage::source("笔刷半径"));
      spin->setRange(mEditor->minimum(), mEditor->maximum());
      spin->setSingleStep(mEditor->singleStep());
      spin->setSuffix(mEditor->suffix());
      spin->setKeyboardTracking(mEditor->keyboardTracking());
      spin->setValue(mEditor->value());
      connect(spin, &QSpinBox::valueChanged, mEditor, &QSpinBox::setValue);
      connect(mEditor, &QSpinBox::valueChanged, spin, &QSpinBox::setValue);
    }
    label->setBuddy(spin);
    row->addWidget(label);
    row->addWidget(spin);
    group->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    return group;
  }
private:
  QSpinBox *mEditor;
};

void setWorkbenchTreeIcon(QTreeWidgetItem *item, const WorkbenchIconId id,
                          const QPalette &palette) {
  item->setData(0, kWorkbenchTreeIconRole, static_cast<int>(id));
  item->setIcon(0, workbenchIcon(id, palette));
}

class DockTitleBar final : public QWidget {
public:
  explicit DockTitleBar(QDockWidget *dock) : QWidget(dock), mDock(dock) {
    setObjectName(QStringLiteral("dockTitleBar"));
    setAccessibleName(dock->windowTitle());
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    mFloatingSize = QSettings().value(QStringLiteral("window/floatingSize/") + dock->objectName()).toSize();
    dock->installEventFilter(this);

    mLayout = new QHBoxLayout(this);
    mTitleLabel = new QLabel(dock->windowTitle(), this);
    mTitleLabel->setObjectName(QStringLiteral("dockTitleLabel"));
    mTitleLabel->setTextFormat(Qt::PlainText);
    mTitleLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    mTitleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    mTitleLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    mLayout->addWidget(mTitleLabel, 1);

    mFloatButton = createButton(QStringLiteral("dockTitleButton"));
    mCloseButton = createButton(QStringLiteral("dockTitleButton"));
    WindowUi::fullScreenAction(dock);
    mLayout->addWidget(mFloatButton);
    mLayout->addWidget(mCloseButton);

    connect(dock, &QDockWidget::windowTitleChanged, this,
            [this](const QString &title) {
              setAccessibleName(title);
              mTitleLabel->setText(title);
            });
    connect(dock, &QDockWidget::featuresChanged, this,
            [this]() { updateActions(); });
    connect(dock, &QDockWidget::topLevelChanged, this,
            [this](bool floating) {
              mFloatingReady = false;
              if (floating) sizeFloatingPanel();
              updateActions();
            });
    connect(mFloatButton, &QToolButton::clicked, this, [this]() {
      if (mDock->features().testFlag(QDockWidget::DockWidgetFloatable)) {
        if (mDock->isFullScreen()) WindowUi::toggleMaximized(mDock);
        mDock->setFloating(!mDock->isFloating());
      }
    });
    connect(mCloseButton, &QToolButton::clicked, mDock, &QWidget::close);
    updateActions();
    AppLanguage::onChanged(this, [this]() { updateActions(); });
  }

  void applyScale(const int scalePercent) {
    QFont titleFont = qApp->font();
    titleFont.setPixelSize(AppTheme::dockTitleFontPixelSize(scalePercent));
    titleFont.setWeight(QFont::Normal);
    mTitleLabel->setFont(titleFont);

    const int paddingX = AppTheme::scaled(6, scalePercent);
    const int paddingY = AppTheme::scaled(1, scalePercent);
    const int spacing = AppTheme::scaled(2, scalePercent);
    const int buttonSize = AppTheme::dockTitleButtonSize(scalePercent);
    const int iconSize = AppTheme::scaled(12, scalePercent);
    mLayout->setContentsMargins(paddingX, paddingY, paddingX, paddingY);
    mLayout->setSpacing(spacing);
    for (QToolButton *button : {mFloatButton, mCloseButton}) {
      button->setFixedSize(buttonSize, buttonSize);
      button->setIconSize(QSize(iconSize, iconSize));
    }

    const int contentHeight =
        std::max(QFontMetrics(titleFont).height(), buttonSize);
    setFixedHeight(std::max(AppTheme::dockTitleHeight(scalePercent),
                            contentHeight + paddingY * 2));
    updateActions();
    updateGeometry();
  }

  QSize sizeHint() const override {
    // QDockWidget reserves the hint even when the bar is fixed. A fallback
    // font's larger label hint must not leave a gap below the painted title.
    return QSize(QWidget::sizeHint().width(), minimumHeight());
  }

  QSize minimumSizeHint() const override {
    return QSize(0, minimumHeight());
  }

protected:
  void changeEvent(QEvent *event) override {
    QWidget::changeEvent(event);
    if (mDock && mFloatButton && mCloseButton &&
        (event->type() == QEvent::PaletteChange ||
         event->type() == QEvent::StyleChange)) updateActions();
  }
  void mousePressEvent(QMouseEvent *event) override { event->ignore(); }
  void mouseMoveEvent(QMouseEvent *event) override { event->ignore(); }
  void mouseReleaseEvent(QMouseEvent *event) override { event->ignore(); }
  void mouseDoubleClickEvent(QMouseEvent *event) override {
    // Let QDockWidget handle its own drag and dock/undock gestures.
    event->ignore();
  }
  bool eventFilter(QObject *watched, QEvent *event) override {
    if (watched == mDock && event->type() == QEvent::Resize && mFloatingReady &&
        mDock->isFloating() && !mDock->isMaximized() && !mDock->isFullScreen()) {
      mFloatingSize = static_cast<QResizeEvent *>(event)->size();
      mDock->setProperty("gswFloatingSize", mFloatingSize);
    }
    return false;
  }

private:
  void sizeFloatingPanel() {
    // Docked extents (a narrow sidebar or full-width log strip) are not useful
    // floating defaults. Keep a separate normal size, never a minimum size.
    const int scale = qApp->property("gswUiScalePercent").toInt();
    const QRect available = mDock->screen()->availableGeometry().adjusted(12, 36, -12, -12);
    if (!mFloatingSize.isValid()) {
      const QSize current = mDock->size();
      const bool usable = current.width() >= AppTheme::scaled(300, scale) &&
          current.height() >= AppTheme::scaled(300, scale) &&
          current.width() < current.height() * 3 && current.height() < current.width() * 3;
      mFloatingSize = usable ? current :
          (mDock->objectName() == QStringLiteral("taskDock")
              ? QSize(AppTheme::scaled(840, scale), AppTheme::scaled(460, scale))
              : QSize(AppTheme::scaled(360, scale), AppTheme::scaled(520, scale)));
    }
    mFloatingSize = mFloatingSize.boundedTo(available.size());
    mDock->resize(mFloatingSize);
    // Keep newly detached title bars reachable, including on small screens.
    if (QApplication::mouseButtons() == Qt::NoButton) {
      mDock->move(std::clamp(mDock->x(), available.left(), available.right() - mDock->width() + 1),
                  std::clamp(mDock->y(), available.top(), available.bottom() - mDock->height() + 1));
    }
    mDock->setProperty("gswFloatingSize", mFloatingSize);
    mFloatingReady = true;
  }

  QToolButton *createButton(const QString &objectName) {
    auto *button = new QToolButton(this);
    button->setObjectName(objectName);
    button->setAutoRaise(true);
    button->setFocusPolicy(Qt::TabFocus);
    return button;
  }

  void updateActions() {
    const QDockWidget::DockWidgetFeatures features = mDock->features();
    const bool canFloat = features.testFlag(QDockWidget::DockWidgetFloatable);
    const bool canClose = features.testFlag(QDockWidget::DockWidgetClosable);
    AppLanguage::bind(this, "toolTip", AppLanguage::source("拖动标题栏移动面板；双击停靠或浮动；Ctrl 拖动保持浮动"));
    const QString floatText = mDock->isFloating() ? QCoreApplication::translate("Workbench", "停靠面板")
                                                  : QCoreApplication::translate("Workbench", "浮动面板");
    mFloatButton->setVisible(canFloat);
    mFloatButton->setEnabled(canFloat);
    mFloatButton->setToolTip(floatText);
    mFloatButton->setAccessibleName(floatText);
    mFloatButton->setIcon(workbenchIcon(WorkbenchIconId::FloatPanel, palette()));

    mCloseButton->setVisible(canClose);
    mCloseButton->setEnabled(canClose);
    AppLanguage::bind(mCloseButton, "toolTip", AppLanguage::source("关闭面板"));
    AppLanguage::bind(mCloseButton, "accessibleName", AppLanguage::source("关闭面板"));
    mCloseButton->setIcon(workbenchIcon(WorkbenchIconId::Close, palette()));
  }

  QDockWidget *mDock = nullptr;
  QHBoxLayout *mLayout = nullptr;
  QLabel *mTitleLabel = nullptr;
  QToolButton *mFloatButton = nullptr;
  QToolButton *mCloseButton = nullptr;
  QSize mFloatingSize;
  bool mFloatingReady = false;
};

void installDockTitleBar(QDockWidget *dock, const int scalePercent) {
  dock->setAllowedAreas(Qt::AllDockWidgetAreas);
  dock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable |
                    QDockWidget::DockWidgetClosable);
  auto *titleBar = new DockTitleBar(dock);
  dock->setTitleBarWidget(titleBar);
  titleBar->applyScale(scalePercent);
}

void updateDockTitleBarScale(QDockWidget *dock, const int scalePercent) {
  if (dock == nullptr || dock->titleBarWidget() == nullptr ||
      dock->titleBarWidget()->objectName() != QStringLiteral("dockTitleBar")) {
    return;
  }
  static_cast<DockTitleBar *>(dock->titleBarWidget())->applyScale(scalePercent);
}

class InspectorCaption final : public QLabel {
public:
  using QLabel::QLabel;

  QSize sizeHint() const override {
    const int width = captionWidth();
    return {width, QLabel::heightForWidth(width)};
  }

  int heightForWidth(int width) const override {
    // QFormLayout measures the entire column but draws each caption only as
    // wide as its own size hint. Use that same width for the line count.
    return QLabel::heightForWidth(qMin(width, captionWidth()));
  }

private:
  int captionWidth() const {
    // Prefer a complete line over QLabel's heuristic balanced wrap. The
    // panel caps this hint for a long caption stacked above its field.
    const auto fm = fontMetrics();
    const int natural = qMax(fm.horizontalAdvance(text()), fm.size(Qt::TextSingleLine, text()).width());
    return qMin(maximumWidth(), natural + 4);
  }
};

class InspectorPanel final : public QFrame {
public:
  using QFrame::QFrame;

  void addRow(QFormLayout *form, const char *source, QLabel *field) {
    auto *caption = AppLanguage::text(new InspectorCaption(this), source);
    caption->setBuddy(field);
    caption->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    caption->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    caption->setWordWrap(true);
    mCaptions.append(caption);
    form->addRow(caption, field);
  }

protected:
  void resizeEvent(QResizeEvent *event) override {
    QFrame::resizeEvent(event);
    // A stacked QFormLayout caption otherwise keeps its single-line width.
    const auto margins = layout()->contentsMargins();
    const int available = qMax(1, event->size().width() - margins.left() - margins.right());
    for (auto *caption : mCaptions)
      if (caption->maximumWidth() != available) caption->setMaximumWidth(available);
  }

private:
  QList<QLabel *> mCaptions;
};

class InspectorValue final : public QLabel {
public:
  using QLabel::QLabel;

  QSize minimumSizeHint() const override {
    // Let WrapLongRows stack a field before it becomes a few letters wide.
    // An unbroken path is not a minimum width for the entire form.
    return {fontMetrics().averageCharWidth() * 13, fontMetrics().height()};
  }

  int heightForWidth(int width) const override {
    // A selectable QLabel lays out its text document lazily and resets the
    // wrap mode on a text/geometry change. Keep native selection and copying:
    // no synthetic spaces, markup, truncated path or separate painted text.
    const int height = QLabel::heightForWidth(width);
    auto *document = findChild<QTextDocument *>();
    if (!document) return height;
    auto option = document->defaultTextOption();
    if (option.wrapMode() == QTextOption::WrapAtWordBoundaryOrAnywhere) return height;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    document->setDefaultTextOption(option);
    return QLabel::heightForWidth(width);
  }

protected:
  void resizeEvent(QResizeEvent *event) override {
    QLabel::resizeEvent(event);
    heightForWidth(event->size().width());
  }
};

QLabel *createValueLabel(QWidget *parent = nullptr) {
  auto *label = new InspectorValue(QStringLiteral("-"), parent);
  label->setObjectName(QStringLiteral("mutedLabel"));
  label->setTextFormat(Qt::PlainText);
  label->setAlignment(Qt::AlignLeft | Qt::AlignTop);
  label->setTextInteractionFlags(Qt::TextSelectableByMouse);
  label->setWordWrap(true);
  return label;
}

QLabel *createSectionTitle(const char *source, QWidget *parent = nullptr) {
  auto *label = AppLanguage::text(new QLabel(parent), source);
  label->setObjectName(QStringLiteral("sectionTitle"));
  return label;
}
} // namespace

void MainWindow::keyPressEvent(QKeyEvent *event) {
  // This is a window-level fallback for an unhandled F10 from a child (e.g.
  // the viewport). Let Qt own popup navigation and return focus to that child.
  if (event->key() == Qt::Key_F10 && event->modifiers() == Qt::NoModifier &&
      isActiveWindow() && !QApplication::activeModalWidget() && !QApplication::activePopupWidget()) {
    auto *bar = qobject_cast<QMenuBar *>(menuWidget());
    if (bar && !bar->isNativeMenuBar() && bar->isVisibleTo(this) && bar->isEnabled()) {
      for (QAction *entry : bar->actions()) {
        if (entry->isVisible() && entry->isEnabled() && entry->menu() && entry->menu()->isEnabled() &&
            !bar->actionGeometry(entry).isEmpty()) {
          // Open a top-level menu, never trigger one of its commands. Taking
          // focus here ourselves would discard the control that Esc returns to.
          if (!event->isAutoRepeat()) bar->setActiveAction(entry);
          event->accept();
          return;
        }
      }
    }
  }
  QMainWindow::keyPressEvent(event);
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event) {
  if (watched == this && mRenderToolbar && mSelectionToolbar && mEditToolbar &&
      (event->type() == QEvent::Resize || event->type() == QEvent::Show ||
       event->type() == QEvent::LayoutRequest)) {
    // Work from the whole row, including space assigned to its last bar.
    int deficit = -contentsRect().width();
    for (auto *bar : {mRenderToolbar, mSelectionToolbar, mEditToolbar})
      if (bar->isVisible()) deficit += bar->sizeHint().width();
    bool changed = false;
    for (auto *bar : {mRenderToolbar, mSelectionToolbar}) {
      if (bar->isVisible() && static_cast<SceneToolBar *>(bar)->fitCaptions(deficit))
        changed = true;
    }
    if (changed && !mToolbarReflowPending) {
      // Qt may already have sized the row using the compact width limits.
      // Refit once, after both bars have invalidated their size hints.
      mToolbarReflowPending = true;
      QTimer::singleShot(0, this, [this] {
        mToolbarReflowPending = false;
        layout()->invalidate();
        layout()->activate();
      });
    }
  }
  if (watched == this && (event->type() == QEvent::Show ||
      event->type() == QEvent::ScreenChangeInternal || event->type() == QEvent::DevicePixelRatioChange) &&
      !mScreenFitPending) {
    mScreenFitPending = true;
    QTimer::singleShot(0, this, [this] {
      mScreenFitPending = false;
      fitOversizedWindowToScreen();
    });
  }
  const bool dropSurface = watched == this || watched == mViewport ||
      (mProjectTree && watched == mProjectTree->viewport());
  if (watched == mViewport && event->type() == QEvent::Resize &&
      mWorkspaceDropCard && mWorkspaceDropCard->isVisible()) refreshWorkspaceDropFeedback();
  if (dropSurface && event->type() == QEvent::DragLeave) {
    mWorkspaceDropCard->hide();
    event->accept();
    return true;
  }
  if (dropSurface && (event->type() == QEvent::DragEnter ||
      event->type() == QEvent::DragMove || event->type() == QEvent::Drop)) {
    auto *drop = static_cast<QDropEvent *>(event);
    if (!drop->mimeData()->hasUrls()) {
      mWorkspaceDropCard->hide();
      drop->ignore();
      return true;
    }
    WorkspaceDropPlan plan = WorkspaceDropPlan::fromUrls(drop->mimeData()->urls());
    const bool canCopy = drop->possibleActions().testFlag(Qt::CopyAction);
    if (!canCopy) {
      plan.kind = WorkspaceDropPlan::Kind::Invalid;
      plan.error = WorkspaceDropPlan::Error::CopyRequired;
    }
    const bool blocked = mHandlingFileDrop || mPointImportActive || mProcessSupervisor.isRunning() || mRecoveryBlocked;
    QString projectError;
    if (!blocked && event->type() == QEvent::Drop && plan.kind == WorkspaceDropPlan::Kind::Project) {
      // Validate in an isolated document before save/discard prompts can touch
      // current edits. This never creates a worker or writes the source.
      WorkspaceDocument candidate;
      if (!candidate.load(plan.paths.constFirst(), &projectError)) {
        plan.kind = WorkspaceDropPlan::Kind::Invalid;
        plan.error = WorkspaceDropPlan::Error::InvalidProject;
        plan.problemPath = plan.paths.constFirst();
      }
    }
    mWorkspaceDropPreview = plan;
    const bool accepted = !blocked && plan.kind != WorkspaceDropPlan::Kind::Invalid && canCopy;
    if (event->type() != QEvent::Drop) {
      refreshWorkspaceDropFeedback();
      mWorkspaceDropCard->show();
      mWorkspaceDropCard->raise();
    } else mWorkspaceDropCard->hide();
    if (!accepted) {
      drop->ignore();
      if (event->type() == QEvent::Drop && canCopy && !mHandlingFileDrop) {
        QScopedValueRollback<bool> active(mHandlingFileDrop, true);
        QMessageBox rejection(QMessageBox::Information, {}, {}, QMessageBox::Ok, this);
        rejection.setObjectName(QStringLiteral("workspaceDropRejectedDialog"));
        rejection.setTextFormat(Qt::PlainText);
        AppLanguage::bind(&rejection, "windowTitle", AppLanguage::source("无法拖入这些文件"));
        const auto refresh = [this, &rejection, plan, blocked] {
          rejection.setText(workspaceDropRejection(plan, blocked));
        };
        AppLanguage::onChanged(&rejection, refresh);
        refresh();
        if (!projectError.isEmpty()) rejection.setDetailedText(projectError);
        rejection.exec();
      }
    } else {
      drop->setDropAction(Qt::CopyAction);
      drop->accept();
      if (event->type() == QEvent::Drop) {
        QScopedValueRollback<bool> active(mHandlingFileDrop, true);
        if (plan.kind == WorkspaceDropPlan::Kind::Project) openProjectFile(plan.paths.constFirst());
        else if (plan.kind == WorkspaceDropPlan::Kind::Media) importDatasetSources(plan.paths);
        else {
          int completed = 0;
          for (const QString &path : plan.paths) {
            if (!importSceneFile(path, SceneImportMode::Append)) break;
            ++completed;
          }
          showWorkspaceDropSummary(completed, plan.paths.size());
        }
      }
    }
    return true;
  }
  return QMainWindow::eventFilter(watched, event);
}

QString MainWindow::workspaceDropRejection(const WorkspaceDropPlan &plan, const bool blocked) const {
  if (blocked) return QCoreApplication::translate("Workbench", "请先等待当前任务或导入操作结束，再拖入文件。");
  switch (plan.error) {
  case WorkspaceDropPlan::Error::Unreadable:
    return QCoreApplication::translate("Workbench", "文件不存在或无法读取：%1").arg(QDir::toNativeSeparators(plan.problemPath));
  case WorkspaceDropPlan::Error::Unsupported:
    return QCoreApplication::translate("Workbench", "不支持此文件类型：%1").arg(QFileInfo(plan.problemPath).fileName());
  case WorkspaceDropPlan::Error::Mixed:
    return QCoreApplication::translate("Workbench", "工程文件必须单独拖入") + QLatin1Char('\n') +
        QCoreApplication::translate("Workbench", "模型与媒体请分批拖入。");
  case WorkspaceDropPlan::Error::InvalidProject:
    return QCoreApplication::translate("Workbench", "无法打开工程") + QLatin1Char('\n') + QDir::toNativeSeparators(plan.problemPath);
  case WorkspaceDropPlan::Error::CopyRequired:
    return QCoreApplication::translate("Workbench", "拖放仅支持复制；原文件不会被移动。");
  default:
    return QCoreApplication::translate("Workbench", "仅支持本地文件和目录；不接受网页链接。");
  }
}

void MainWindow::refreshWorkspaceDropFeedback() {
  const auto &plan = mWorkspaceDropPreview;
  const bool blocked = mHandlingFileDrop || mProcessSupervisor.isRunning() || mRecoveryBlocked;
  if (blocked || plan.kind == WorkspaceDropPlan::Kind::Invalid) {
    mWorkspaceDropTitle->setText(QCoreApplication::translate("Workbench", "无法拖入这些文件"));
    mWorkspaceDropDetail->setText(workspaceDropRejection(plan, blocked));
  } else if (plan.kind == WorkspaceDropPlan::Kind::Models) {
    mWorkspaceDropTitle->setText(QCoreApplication::translate("Workbench", "松开以追加 %1 个模型").arg(plan.paths.size()));
    mWorkspaceDropDetail->setText(QCoreApplication::translate("Workbench", "保留现有对象、源坐标和裁剪；不自动配准。"));
  } else if (plan.kind == WorkspaceDropPlan::Kind::Media) {
    mWorkspaceDropTitle->setText(QCoreApplication::translate("Workbench", "松开以添加 %1 个媒体来源").arg(plan.paths.size()));
    mWorkspaceDropDetail->setText(QCoreApplication::translate("Workbench", "支持照片、视频和目录；确认抽帧设置后再导入，不自动训练。"));
  } else {
    mWorkspaceDropTitle->setText(QCoreApplication::translate("Workbench", "松开以打开工程"));
    mWorkspaceDropDetail->setText(QCoreApplication::translate("Workbench", "切换前会询问保存当前修改。"));
  }
  const int width = qMax(160, qMin(640, mViewport->width() - 32));
  mWorkspaceDropCard->setFixedWidth(width);
  mWorkspaceDropCard->adjustSize();
  mWorkspaceDropCard->move((mViewport->width() - width) / 2,
      qMax(16, (mViewport->height() - mWorkspaceDropCard->height()) / 2));
}

void MainWindow::showWorkspaceDropSummary(const int completed, const int total) {
  mWorkspaceDropCompleted = completed;
  mWorkspaceDropTotal = total;
  mWorkspaceDropSummary = QCoreApplication::translate("Workbench", "已追加 %1 / %2 个模型文件").arg(completed).arg(total)
      + QStringLiteral(" · ") + (completed == total
          ? QCoreApplication::translate("Workbench", "原有对象与原文件保持不变。")
          : QCoreApplication::translate("Workbench", "第 %1 个文件未导入。已保留此前的图层，后续文件未处理。").arg(completed + 1));
  statusBar()->showMessage(mWorkspaceDropSummary, 8000);
}

void MainWindow::moveEvent(QMoveEvent *event) {
  QMainWindow::moveEvent(event);
  scheduleAutomaticUiScale();
}

void MainWindow::resizeEvent(QResizeEvent *event) {
  QMainWindow::resizeEvent(event);
  scheduleDockAdaptation();
  scheduleAutomaticUiScale();
}

void MainWindow::createActions() {
  mNewProjectAction = AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::NewProject, palette()),
                                  QCoreApplication::translate("Workbench", "新建工程"), this), AppLanguage::source("新建工程"));
  mNewProjectAction->setObjectName(QStringLiteral("newProjectAction"));
  mNewProjectAction->setShortcut(QKeySequence::New);
  AppLanguage::bind(mNewProjectAction, "toolTip", AppLanguage::source("新建工程"));
  connect(mNewProjectAction, &QAction::triggered, this,
          &MainWindow::newProject);

  mOpenProjectAction =
      AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::OpenProject, palette()),
                  QCoreApplication::translate("Workbench", "打开工程"), this), AppLanguage::source("打开工程"));
  mOpenProjectAction->setShortcut(QKeySequence::Open);
  AppLanguage::bind(mOpenProjectAction, "toolTip", AppLanguage::source("打开工程"));
  connect(mOpenProjectAction, &QAction::triggered, this, [this]() {
    const QString filePath = QFileDialog::getOpenFileName(
        this, QCoreApplication::translate("Workbench", "打开 Gaussian Splatting Workbench 工程"), {},
        QCoreApplication::translate("Workbench", "GSW 工程 (*.gsw *.gsw.json *.gswjson);;JSON (*.json);;所有文件 (*.*)"));
    if (!filePath.isEmpty()) {
      openProjectFile(filePath);
    }
  });

  mSaveAction = AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::Save, palette()),
                            QCoreApplication::translate("Workbench", "保存工程"), this), AppLanguage::source("保存工程"));
  mSaveAction->setObjectName(QStringLiteral("saveProjectAction"));
  mSaveAction->setShortcut(QKeySequence::Save);
  AppLanguage::bind(mSaveAction, "toolTip", AppLanguage::source("保存工程"));
  connect(mSaveAction, &QAction::triggered, this,
          [this]() { saveProject(false); });

  mSaveAsAction = AppLanguage::text(new QAction(QCoreApplication::translate("Workbench", "工程另存为..."), this), AppLanguage::source("工程另存为..."));
  mSaveAsAction->setObjectName(QStringLiteral("saveProjectAsAction"));
  mSaveAsAction->setShortcut(QKeySequence::SaveAs);
  connect(mSaveAsAction, &QAction::triggered, this,
          [this]() { saveProject(true); });

  mRecoveryCenterAction =
      AppLanguage::text(new QAction(QCoreApplication::translate("Workbench", "恢复中心..."), this), AppLanguage::source("恢复中心..."));
  mRecoveryCenterAction->setObjectName(
      QStringLiteral("recoveryCenterAction"));
  AppLanguage::bind(mRecoveryCenterAction, "toolTip", AppLanguage::source("恢复异常退出时保留的未命名工程"));
  connect(mRecoveryCenterAction, &QAction::triggered, this,
          [this]() { showRecoveryCenter(false); });

  mSnapshotHistoryAction =
      AppLanguage::text(new QAction(QCoreApplication::translate("Workbench", "版本历史..."), this), AppLanguage::source("版本历史..."));
  mSnapshotHistoryAction->setObjectName(
      QStringLiteral("snapshotHistoryAction"));
  AppLanguage::bind(mSnapshotHistoryAction, "toolTip", AppLanguage::source("查看并恢复工程自动快照"));
  connect(mSnapshotHistoryAction, &QAction::triggered, this,
          &MainWindow::showSnapshotHistory);

  mConfigureBackupAction =
      AppLanguage::text(new QAction(QCoreApplication::translate("Workbench", "设置第二存储位置..."), this), AppLanguage::source("设置第二存储位置..."));
  mConfigureBackupAction->setObjectName(
      QStringLiteral("configureExternalBackupAction"));
  connect(mConfigureBackupAction, &QAction::triggered, this,
          &MainWindow::configureExternalBackup);

  mExternalBackupsAction =
      AppLanguage::text(new QAction(QCoreApplication::translate("Workbench", "外部备份与恢复..."), this), AppLanguage::source("外部备份与恢复..."));
  mExternalBackupsAction->setObjectName(
      QStringLiteral("externalBackupsAction"));
  connect(mExternalBackupsAction, &QAction::triggered, this,
          &MainWindow::showExternalBackups);

  mImportDatasetAction =
      AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::ImportMedia, palette()),
                  QCoreApplication::translate("Workbench", "添加照片/视频..."), this), AppLanguage::source("添加照片/视频..."));
  mImportDatasetAction->setObjectName(QStringLiteral("importDatasetAction"));
  AppLanguage::bind(mImportDatasetAction, "toolTip", AppLanguage::source("直接选择照片或视频；视频会自动抽帧"));
  connect(mImportDatasetAction, &QAction::triggered, this,
          &MainWindow::importDataset);

  mImportDatasetDirectoryAction =
      AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::Folder, palette()),
                  QCoreApplication::translate("Workbench", "添加媒体目录..."), this), AppLanguage::source("添加媒体目录..."));
  mImportDatasetDirectoryAction->setObjectName(
      QStringLiteral("importDatasetDirectoryAction"));
  AppLanguage::bind(mImportDatasetDirectoryAction, "toolTip", AppLanguage::source("递归添加目录中的照片与视频"));
  connect(mImportDatasetDirectoryAction, &QAction::triggered, this,
          &MainWindow::importDatasetDirectory);

  mImportCameraDatasetAction = AppLanguage::text(new QAction(
      workbenchIcon(WorkbenchIconId::Camera, palette()),
      QCoreApplication::translate("Workbench", "导入已知相机数据集…"), this), AppLanguage::source("导入已知相机数据集…"));
  mImportCameraDatasetAction->setObjectName(QStringLiteral("importCameraDatasetAction"));
  AppLanguage::bind(mImportCameraDatasetAction, "toolTip", AppLanguage::source(
      "导入 Blender transforms、COLMAP 或规范 JSON；锁定相机，保留划分和尺度来源，不重跑 SfM"));
  connect(mImportCameraDatasetAction, &QAction::triggered, this, &MainWindow::importCameraDataset);

  mAttachDatasetAction =
      AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::Dataset, palette()),
                  QCoreApplication::translate("Workbench", "关联已有数据集..."), this), AppLanguage::source("关联已有数据集..."));
  mAttachDatasetAction->setObjectName(QStringLiteral("attachDatasetAction"));
  AppLanguage::bind(mAttachDatasetAction, "toolTip", AppLanguage::source("直接关联现有 images/input 与 COLMAP sparse 数据，不复制文件"));
  connect(mAttachDatasetAction, &QAction::triggered, this,
          &MainWindow::attachExistingDataset);

  mImportSceneAction =
      AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::ImportModel, palette()),
                  QCoreApplication::translate("Workbench", "导入模型"), this), AppLanguage::source("导入模型"));
  mImportSceneAction->setObjectName(QStringLiteral("importSceneAction"));
  AppLanguage::bind(mImportSceneAction, "toolTip", AppLanguage::source("导入 LAS/LAZ、XYZ/CSV 点云、PLY 点云或网格、SPZ/GLB 高斯以及 E57 或 Cyclone PTX 多站扫描。"));
  mImportTextColumnsAction=AppLanguage::text(new QAction(this),AppLanguage::source("导入文本点云（自选列）"));
  mImportTextColumnsAction->setObjectName(QStringLiteral("importTextPointColumnsAction"));
  AppLanguage::bind(mImportTextColumnsAction,"toolTip",AppLanguage::source("始终预览并选择坐标、RGB 和强度列，包括工作台导出的标准文件。"));
  connect(mImportTextColumnsAction,&QAction::triggered,this,&MainWindow::chooseTextPointColumns);
  connect(mImportSceneAction, &QAction::triggered, this,
          &MainWindow::importScene);

  mClearDatasetAction =
      AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::Delete, palette()),
                  QCoreApplication::translate("Workbench", "清理数据集..."), this), AppLanguage::source("清理数据集..."));
  mClearDatasetAction->setObjectName(QStringLiteral("clearDatasetAction"));
  AppLanguage::bind(mClearDatasetAction, "toolTip", AppLanguage::source("清理托管数据集，或仅解除外部数据集关联"));
  connect(mClearDatasetAction, &QAction::triggered, this,
          &MainWindow::clearDatasetImport);

  mClearReconstructionAction =
      AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::Delete, palette()),
                  QCoreApplication::translate("Workbench", "清理重建结果..."), this), AppLanguage::source("清理重建结果..."));
  mClearReconstructionAction->setObjectName(
      QStringLiteral("clearReconstructionAction"));
  AppLanguage::bind(mClearReconstructionAction, "toolTip", AppLanguage::source("只清理托管数据集内的 COLMAP 结果，保留照片和场景"));
  connect(mClearReconstructionAction, &QAction::triggered, this,
          &MainWindow::clearReconstructionImport);

  mClearSceneAction =
      AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::Remove, palette()),
                  QCoreApplication::translate("Workbench", "卸载所选模型"), this), AppLanguage::source("卸载所选模型"));
  mClearSceneAction->setObjectName(QStringLiteral("clearSceneAction"));
  AppLanguage::bind(mClearSceneAction, "toolTip", AppLanguage::source("仅从工程卸载所选模型，不删除原始模型或训练输出文件。"));
  connect(mClearSceneAction, &QAction::triggered, this,
          &MainWindow::clearSceneImport);

  mClearTasksAction =
      AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::ClearSelection, palette()),
                  QCoreApplication::translate("Workbench", "清空任务记录..."), this), AppLanguage::source("清空任务记录..."));
  mClearTasksAction->setObjectName(QStringLiteral("clearTasksAction"));
  AppLanguage::bind(mClearTasksAction, "toolTip", AppLanguage::source("清空当前窗口中的任务表和日志，不删除任务输出"));
  connect(mClearTasksAction, &QAction::triggered, this,
          &MainWindow::clearTaskHistory);

  auto *environmentAction =
      AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::Settings, palette()),
                  QCoreApplication::translate("Workbench", "检查环境"), this), AppLanguage::source("检查环境"));
  environmentAction->setShortcut(QKeySequence(QStringLiteral("F6")));
  AppLanguage::bind(environmentAction, "toolTip", AppLanguage::source("检查训练与重建环境"));
  connect(environmentAction, &QAction::triggered, this,
          &MainWindow::runEnvironmentCheck);
  environmentAction->setObjectName(QStringLiteral("environmentAction"));

  mReconstructAction =
      AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::Reconstruct, palette()),
                  QCoreApplication::translate("Workbench", "COLMAP 重建..."), this), AppLanguage::source("COLMAP 重建..."));
  mReconstructAction->setShortcut(QKeySequence(QStringLiteral("F7")));
  AppLanguage::bind(mReconstructAction, "toolTip", AppLanguage::source("计算相机位姿与稀疏点云 (F7)"));
  mReconstructAction->setObjectName(QStringLiteral("reconstructAction"));
  connect(mReconstructAction, &QAction::triggered, this,
          &MainWindow::startReconstruction);

  mTrainAction = AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::Train, palette()),
                             QCoreApplication::translate("Workbench", "开始训练..."), this), AppLanguage::source("开始训练..."));
  AppLanguage::bind(mTrainAction, "toolTip", AppLanguage::source("启动当前工程训练"));
  connect(mTrainAction, &QAction::triggered, this, &MainWindow::startTraining);

  mGenerateMeshAction = AppLanguage::text(new QAction(this), AppLanguage::source("生成网格..."));
  mGenerateMeshAction->setObjectName(QStringLiteral("generateMeshAction"));
  AppLanguage::bind(mGenerateMeshAction, "toolTip", AppLanguage::source("从训练输出生成网格，并可烘焙照片纹理"));
  connect(mGenerateMeshAction, &QAction::triggered, this, &MainWindow::startMeshGeneration);

  mPauseTrainingAction = AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::Pause, palette()), {}, this), AppLanguage::source("暂停训练"));
  mPauseTrainingAction->setObjectName(QStringLiteral("pauseTrainingAction"));
  AppLanguage::bind(mPauseTrainingAction, "toolTip", AppLanguage::source("保存完整训练状态后暂停并释放显存（3DGS / 2DGS 训练阶段）"));
  connect(mPauseTrainingAction, &QAction::triggered, this, &MainWindow::pauseTraining);
  mResumeTrainingAction = AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::Resume, palette()), {}, this), AppLanguage::source("继续训练"));
  mResumeTrainingAction->setObjectName(QStringLiteral("resumeTrainingAction"));
  AppLanguage::bind(mResumeTrainingAction, "toolTip", AppLanguage::source("从当前工程的完整训练检查点继续，保留优化器与迭代进度"));
  connect(mResumeTrainingAction, &QAction::triggered, this, &MainWindow::resumeTraining);
  mGenerationHistoryAction = AppLanguage::text(new QAction(this), AppLanguage::source("实验与生成档案"));
  mGenerationHistoryAction->setObjectName(QStringLiteral("generationHistoryAction"));
  connect(mGenerationHistoryAction, &QAction::triggered, this, &MainWindow::showGenerationHistory);
  mExistingTrainingAction = AppLanguage::text(new QAction(this), AppLanguage::source("连接现有训练任务"));
  mExistingTrainingAction->setObjectName(QStringLiteral("existingTrainingAction"));
  connect(mExistingTrainingAction, &QAction::triggered, this, &MainWindow::showExistingTraining);

  mStopAction = AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::Stop, palette()),
                            QCoreApplication::translate("Workbench", "停止任务"), this), AppLanguage::source("停止任务"));
  AppLanguage::bind(mStopAction, "toolTip", AppLanguage::source("停止当前任务"));
  mStopAction->setEnabled(false);
  connect(mStopAction, &QAction::triggered, &mProcessSupervisor,
          &ProcessSupervisor::stop);

  auto *resetCameraAction =
      AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::FitView, palette()),
                  QCoreApplication::translate("Workbench", "重置视图"), this), AppLanguage::source("重置视图"));
  resetCameraAction->setShortcut(QKeySequence(QStringLiteral("Home")));
  AppLanguage::bind(resetCameraAction, "toolTip", AppLanguage::source("重置视图"));
  connect(resetCameraAction, &QAction::triggered, mViewport,
          &NativeViewport::resetCamera);
  resetCameraAction->setObjectName(QStringLiteral("resetCameraAction"));

  mRenderModeActionGroup = new QActionGroup(this);
  mRenderModeActionGroup->setExclusive(true);
  mGaussianRenderAction = AppLanguage::text(new QAction(QCoreApplication::translate("Workbench", "高斯"), this), AppLanguage::source("高斯"));
  mGaussianRenderAction->setObjectName(QStringLiteral("gaussianRenderAction"));
  mGaussianRenderAction->setCheckable(true);
  mGaussianRenderAction->setEnabled(false);
  AppLanguage::bind(mGaussianRenderAction, "toolTip", AppLanguage::source("使用缩放、旋转与透明度显示高斯；支持时将属性常驻显存，仅更新深度顺序，不降低精度"));
  mRenderModeActionGroup->addAction(mGaussianRenderAction);
  connect(mGaussianRenderAction, &QAction::triggered, this, [this]() {
    mViewport->setRenderMode(NativeViewport::RenderMode::Gaussians);
  });

  mMeshRenderAction = AppLanguage::text(new QAction(QCoreApplication::translate("Workbench", "网格"), this), AppLanguage::source("网格"));
  mMeshRenderAction->setObjectName(QStringLiteral("meshRenderAction"));
  mMeshRenderAction->setCheckable(true);
  mMeshRenderAction->setEnabled(false);
  AppLanguage::bind(mMeshRenderAction, "toolTip", AppLanguage::source("显示 PLY 面拓扑三角化后的着色网格"));
  mRenderModeActionGroup->addAction(mMeshRenderAction);
  connect(mMeshRenderAction, &QAction::triggered, this, [this]() {
    mViewport->setRenderMode(NativeViewport::RenderMode::Mesh);
  });

  mPointRenderAction = AppLanguage::text(new QAction(QCoreApplication::translate("Workbench", "点云"), this), AppLanguage::source("点云"));
  mPointRenderAction->setObjectName(QStringLiteral("pointRenderAction"));
  mPointRenderAction->setCheckable(true);
  mPointRenderAction->setChecked(true);
  AppLanguage::bind(mPointRenderAction, "toolTip", AppLanguage::source("显示静态点云或训练中持续增密的高斯中心点"));
  mRenderModeActionGroup->addAction(mPointRenderAction);
  connect(mPointRenderAction, &QAction::triggered, this, [this]() {
    mViewport->setRenderMode(NativeViewport::RenderMode::Points);
  });

  mShowCamerasAction = AppLanguage::text(new QAction(this), AppLanguage::source("显示相机"));
  mShowCamerasAction->setObjectName(QStringLiteral("showCamerasAction"));
  mShowCamerasAction->setCheckable(true);
  mShowCamerasAction->setChecked(
      QSettings().value(QStringLiteral("view/showCameras"), false).toBool());
  mShowCamerasAction->setEnabled(false);
  AppLanguage::bind(mShowCamerasAction, "toolTip", AppLanguage::source("在拍摄位置显示蓝色相机框；Shift + 滚轮单独调整相机大小，普通滚轮缩放视图。"));
  mViewport->setShowCameras(mShowCamerasAction->isChecked());
  connect(mShowCamerasAction, &QAction::toggled, this,
          [this](const bool enabled) {
            QSettings().setValue(QStringLiteral("view/showCameras"), enabled);
            mViewport->setShowCameras(enabled);
            refreshCameraPhotoBinding();
          });
  const auto addCameraOption = [this](const char *label, const char *id,
                                   const QString &key, auto setter) {
    auto *action = AppLanguage::text(new QAction(this), label);
    action->setObjectName(QString::fromLatin1(id));
    action->setCheckable(true);
    action->setChecked(QSettings().value(key, false).toBool());
    action->setEnabled(false);
    (mViewport->*setter)(action->isChecked());
    connect(action, &QAction::toggled, this, [this,key,setter](bool enabled) {
      QSettings().setValue(key, enabled);
      (mViewport->*setter)(enabled);
      refreshCameraPhotoBinding();
    });
    return action;
  };
  mShowCameraPhotosAction = addCameraOption(AppLanguage::source("照片缩略图"),
      "showCameraPhotosAction", QStringLiteral("view/showCameraPhotos"),
      &NativeViewport::setShowCameraPhotos);
  AppLanguage::bind(mShowCameraPhotosAction, "toolTip", AppLanguage::source("在相机牌显示可核实的照片；双击相机牌查看原图。"));
  mShowCameraLabelsAction = addCameraOption(AppLanguage::source("显示相机标签"),
      "showCameraLabelsAction", QStringLiteral("view/showCameraLabels"), &NativeViewport::setShowCameraLabels);
  AppLanguage::bind(mShowCameraLabelsAction, "toolTip", AppLanguage::source("在视口显示照片名称和引线；相机密集时优先显示选中项。"));
  mShowCameraFrustumsAction = addCameraOption(AppLanguage::source("完整视锥"),
      "showCameraFrustumsAction", QStringLiteral("view/showCameraFrustums"),
      &NativeViewport::setShowCameraFrustums);
  mShowCameraOrderAction = addCameraOption(AppLanguage::source("相机连线（按记录顺序）"),
      "showCameraRecordOrderAction", QStringLiteral("view/showCameraRecordOrder"),
      &NativeViewport::setShowCameraRecordOrder);
  AppLanguage::bind(mShowCameraOrderAction, "toolTip", AppLanguage::source("记录顺序不一定是实际拍摄路线。"));

  mTaskPreviewAction = AppLanguage::text(new QAction(this), AppLanguage::source("任务预览"));
  mTaskPreviewAction->setObjectName(QStringLiteral("taskPreviewAction"));
  mTaskPreviewAction->setCheckable(true);
  mTaskPreviewAction->setEnabled(false);
  AppLanguage::bind(mTaskPreviewAction, "toolTip", AppLanguage::source("切换任务预览与原场景；原模型和变换始终保留。训练中预览限制为 30 FPS，优先将 GPU 资源留给训练。"));
  connect(mTaskPreviewAction, &QAction::toggled, mViewport,
          &NativeViewport::setProcessingPreviewVisible);
  connect(mViewport, &NativeViewport::processingPreviewChanged, this, [this]() {
    const QSignalBlocker blocker(mTaskPreviewAction);
    mTaskPreviewAction->setEnabled(mViewport->hasProcessingPreview());
    mTaskPreviewAction->setChecked(mViewport->processingPreviewVisible());
  });
  mPausePreviewAction = AppLanguage::text(new QAction(this), AppLanguage::source("暂停预览"));
  mPausePreviewAction->setObjectName(QStringLiteral("pausePreviewAction"));
  mPausePreviewAction->setCheckable(true);
  mPausePreviewAction->setEnabled(false);
  AppLanguage::bind(mPausePreviewAction, "toolTip", AppLanguage::source("仅冻结任务画面，不暂停训练或网格任务；恢复后读取最新可用画面。"));
  connect(mPausePreviewAction, &QAction::toggled, mViewport, &NativeViewport::setProcessingPreviewPaused);
  connect(mViewport, &NativeViewport::processingPreviewChanged, this, [this]() {
    const QSignalBlocker blocker(mPausePreviewAction);
    mPausePreviewAction->setEnabled(mViewport->hasProcessingPreview() ||
        (mProcessSupervisor.isRunning() &&
         (mPendingTraining || mPendingReconstruction || mPendingMesh)));
    mPausePreviewAction->setChecked(mViewport->processingPreviewPaused());
  });

  mEditModeActionGroup = new QActionGroup(this);
  mEditModeActionGroup->setExclusive(true);

  mInspectAction = AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::Inspect, palette()),
                               QCoreApplication::translate("Workbench", "查看"), this), AppLanguage::source("查看"));
  mInspectAction->setCheckable(true);
  mInspectAction->setChecked(true);
  mInspectAction->setShortcut(QKeySequence(QStringLiteral("V")));
  AppLanguage::bind(mInspectAction, "toolTip", AppLanguage::source("查看与导航 (V)"));
  mEditModeActionGroup->addAction(mInspectAction);
  connect(mInspectAction, &QAction::triggered, this, [this]() {
    mViewport->setInteractionMode(NativeViewport::InteractionMode::Inspect);
  });

  mLockEditToolsAction = AppLanguage::text(new QAction(this), AppLanguage::source("锁定编辑工具"));
  mLockEditToolsAction->setObjectName(QStringLiteral("lockEditToolsAction"));
  mLockEditToolsAction->setCheckable(true);
  mLockEditToolsAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+L")));
  AppLanguage::bind(mLockEditToolsAction, "toolTip", AppLanguage::source("锁定/解锁编辑工具 (Ctrl+Shift+L)：隐藏操作手柄，禁用变换、选择与删除工具；仍可旋转、平移和缩放视角。"));
  mLockEditToolsAction->setChecked(
      QSettings().value(QStringLiteral("view/editToolsLocked"), false).toBool());
  mViewport->setEditToolsLocked(mLockEditToolsAction->isChecked());
  connect(mLockEditToolsAction, &QAction::toggled, mViewport,
          &NativeViewport::setEditToolsLocked);
  connect(mViewport, &NativeViewport::editToolsLockedChanged, this, [this](bool locked) {
    const QSignalBlocker blocker(mLockEditToolsAction);
    mLockEditToolsAction->setChecked(locked);
    setWorkbenchActionIcon(mLockEditToolsAction,
        locked ? WorkbenchIconId::Locked : WorkbenchIconId::Unlocked, palette());
    QSettings().setValue(QStringLiteral("view/editToolsLocked"), locked);
    updateEditActions();
  });

  mFindModelAction = AppLanguage::text(new QAction(QCoreApplication::translate("Workbench", "查找模型"), this), AppLanguage::source("查找模型"));
  mObservationTrackballAction = AppLanguage::text(new QAction(this), AppLanguage::source("观察轨迹球"));
  mObservationTrackballAction->setObjectName(QStringLiteral("observationTrackballAction"));
  mObservationTrackballAction->setCheckable(true);
  mObservationTrackballAction->setChecked(QSettings().value(QStringLiteral("view/showObservationTrackball"), true).toBool());
  AppLanguage::bind(mObservationTrackballAction, "toolTip", AppLanguage::source(
      "观察导航：显示或隐藏轨迹球，左键拖动环绕\n"
      "双击设旋转中心，仅供导航。测量请核对源坐标。\n"
      "Ctrl+左键平移，Shift+左键缩放\n"
      "远处的中心可能偏移，请拉近后换角度复查。"));
  mViewport->setShowObservationTrackball(mObservationTrackballAction->isChecked());
  connect(mObservationTrackballAction, &QAction::toggled, this, [this](bool visible) {
    mViewport->setShowObservationTrackball(visible);
    QSettings().setValue(QStringLiteral("view/showObservationTrackball"), visible);
  });
  mFindModelAction->setObjectName(QStringLiteral("findModelAction"));
  mFindModelAction->setShortcut(QKeySequence(QStringLiteral("F")));
  AppLanguage::bind(mFindModelAction, "toolTip", AppLanguage::source("自动选中模型并按完整范围拉近视角 (F)"));
  connect(mFindModelAction, &QAction::triggered, this, [this]() {
    if (mViewport->focusModel()) {
      statusBar()->showMessage(
          mViewport->editToolsLocked()
              ? QCoreApplication::translate("Workbench", "已找到并聚焦模型；编辑工具保持锁定")
              : QCoreApplication::translate("Workbench", "已找到并聚焦模型；G 移动，R 旋转，S 缩放"),
          4500);
    } else {
      statusBar()->showMessage(QCoreApplication::translate("Workbench", "当前没有可查找的模型"), 3500);
    }
  });

  mShowSelectedModelsAction = AppLanguage::text(new QAction(this), AppLanguage::source("显示所选模型"));
  mHideSelectedModelsAction = AppLanguage::text(new QAction(this), AppLanguage::source("隐藏所选模型"));
  mIsolateSelectedModelsAction = AppLanguage::text(new QAction(this), AppLanguage::source("仅显示所选模型"));
  mShowAllModelsAction = AppLanguage::text(new QAction(this), AppLanguage::source("显示全部模型"));
  mE57IntensityAction=AppLanguage::text(new QAction(this),AppLanguage::source("按强度显示扫描站"));
  mE57IntensityAction->setObjectName(QStringLiteral("e57IntensityAction"));
  mE57IntensityAction->setCheckable(true);
  mE57IntensityAction->setEnabled(false);
  mE57IntensityAction->setVisible(false);
  AppLanguage::bind(mE57IntensityAction,"toolTip",AppLanguage::source("仅改变当前站的显示：以文件内有效强度范围绘制灰度，缺测为紫色。关闭后恢复原始颜色。"));
  connect(mE57IntensityAction,&QAction::triggered,this,[this](bool on){
    QScopedValueRollback<bool> preserve(mPreserveProjectTree,true);
    mWorkspace.setPointIntensityView(mWorkspace.activeSceneId(),on);
  });
  mTextIntensityAction=AppLanguage::text(new QAction(this),AppLanguage::source("按强度显示点云"));
  mTextIntensityAction->setObjectName(QStringLiteral("textPointIntensityAction"));
  mTextIntensityAction->setCheckable(true);mTextIntensityAction->setVisible(false);
  AppLanguage::bind(mTextIntensityAction,"toolTip",AppLanguage::source("按原始强度显示灰度，缺测为紫色；切换不改变坐标、颜色或强度值。"));
  connect(mTextIntensityAction,&QAction::triggered,this,[this](bool on){
    QScopedValueRollback<bool> preserve(mPreserveProjectTree,true);
    mWorkspace.setPointIntensityView(mWorkspace.activeSceneId(),on);
  });
  mShowSelectedModelsAction->setObjectName(QStringLiteral("showSelectedModelsAction"));
  mHideSelectedModelsAction->setObjectName(QStringLiteral("hideSelectedModelsAction"));
  mIsolateSelectedModelsAction->setObjectName(QStringLiteral("isolateSelectedModelsAction"));
  mShowAllModelsAction->setObjectName(QStringLiteral("showAllModelsAction"));
  for (auto *action : {mShowSelectedModelsAction, mHideSelectedModelsAction,
                       mIsolateSelectedModelsAction, mShowAllModelsAction})
    AppLanguage::bind(action, "toolTip", AppLanguage::source("只切换视口显示，不卸载模型或修改源文件；隐藏状态随工程保存。"));
  connect(mShowSelectedModelsAction, &QAction::triggered, this,
          [this] { setSceneVisibility(selectedSceneTreeIds(), true); });
  connect(mHideSelectedModelsAction, &QAction::triggered, this,
          [this] { setSceneVisibility(selectedSceneTreeIds(), false); });
  connect(mIsolateSelectedModelsAction, &QAction::triggered, this, &MainWindow::isolateSceneTreeSelection);
  connect(mShowAllModelsAction, &QAction::triggered, this, [this] {
    QStringList ids;
    for (const auto &object : mWorkspace.sceneObjects()) ids.append(object.id);
    setSceneVisibility(ids, true);
  });

  mMoveModelAction = AppLanguage::text(new QAction(QCoreApplication::translate("Workbench", "移动模型"), this), AppLanguage::source("移动模型"));
  mMoveModelAction->setObjectName(QStringLiteral("moveModelAction"));
  mMoveModelAction->setCheckable(true);
  mMoveModelAction->setShortcut(QKeySequence(QStringLiteral("G")));
  AppLanguage::bind(mMoveModelAction, "toolTip", AppLanguage::source("Blender 式模态移动 (G)：X/Y/Z 约束，Shift+轴锁定平面，Ctrl 吸附"));
  mEditModeActionGroup->addAction(mMoveModelAction);
  connect(mMoveModelAction, &QAction::triggered, mViewport,
          &NativeViewport::selectModelForMove);

  mRotateModelAction = AppLanguage::text(new QAction(QCoreApplication::translate("Workbench", "旋转模型"), this), AppLanguage::source("旋转模型"));
  mRotateModelAction->setObjectName(QStringLiteral("rotateModelAction"));
  mRotateModelAction->setCheckable(true);
  mRotateModelAction->setShortcut(QKeySequence(QStringLiteral("R")));
  AppLanguage::bind(mRotateModelAction, "toolTip", AppLanguage::source("Blender 式旋转 (R)，再次按 R 使用轨迹球自由旋转"));
  mEditModeActionGroup->addAction(mRotateModelAction);
  connect(mRotateModelAction, &QAction::triggered, mViewport,
          &NativeViewport::selectModelForRotate);

  mScaleModelAction = AppLanguage::text(new QAction(QCoreApplication::translate("Workbench", "缩放模型"), this), AppLanguage::source("缩放模型"));
  mScaleModelAction->setObjectName(QStringLiteral("scaleModelAction"));
  mScaleModelAction->setCheckable(true);
  mScaleModelAction->setShortcut(QKeySequence(QStringLiteral("S")));
  AppLanguage::bind(mScaleModelAction, "toolTip", AppLanguage::source("Blender 式缩放 (S)：轴向、平面与等比缩放，Ctrl 吸附"));
  mEditModeActionGroup->addAction(mScaleModelAction);
  connect(mScaleModelAction, &QAction::triggered, mViewport,
          &NativeViewport::selectModelForScale);

  mRectangleAction =
      AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::BoxSelect, palette()),
                  QCoreApplication::translate("Workbench", "框选"), this), AppLanguage::source("框选"));
  mRectangleAction->setCheckable(true);
  mRectangleAction->setShortcut(QKeySequence(QStringLiteral("Shift+R")));
  AppLanguage::bind(mRectangleAction, "toolTip", AppLanguage::source("矩形选择 (Shift+R)，Shift 添加，Alt 减去，Ctrl+左键旋转"));
  mEditModeActionGroup->addAction(mRectangleAction);
  connect(mRectangleAction, &QAction::triggered, this, [this]() {
    mViewport->setInteractionMode(NativeViewport::InteractionMode::Rectangle);
  });

  mLassoAction =
      AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::Lasso, palette()),
                  QCoreApplication::translate("Workbench", "套索"), this), AppLanguage::source("套索"));
  mLassoAction->setCheckable(true);
  mLassoAction->setShortcut(QKeySequence(QStringLiteral("L")));
  AppLanguage::bind(mLassoAction, "toolTip", AppLanguage::source("套索选择 (L)，Shift 添加，Alt 减去，Ctrl+左键旋转"));
  mEditModeActionGroup->addAction(mLassoAction);
  connect(mLassoAction, &QAction::triggered, this, [this]() {
    mViewport->setInteractionMode(NativeViewport::InteractionMode::Lasso);
  });

  mBrushAction =
      AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::Brush, palette()),
                  QCoreApplication::translate("Workbench", "笔刷"), this), AppLanguage::source("笔刷"));
  mBrushAction->setCheckable(true);
  mBrushAction->setShortcut(QKeySequence(QStringLiteral("B")));
  AppLanguage::bind(mBrushAction, "toolTip", AppLanguage::source("连续笔刷选择 (B)，Shift 添加，Alt 减去，Ctrl+左键旋转"));
  mEditModeActionGroup->addAction(mBrushAction);
  connect(mBrushAction, &QAction::triggered, this, [this]() {
    mViewport->setInteractionMode(NativeViewport::InteractionMode::Brush);
  });

  mVisibleOnlyAction =
      AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::VisibleOnly, palette()),
                  QCoreApplication::translate("Workbench", "仅选择可见点"), this), AppLanguage::source("仅选择可见点"));
  mVisibleOnlyAction->setCheckable(true);
  mVisibleOnlyAction->setChecked(true);
  AppLanguage::bind(mVisibleOnlyAction, "toolTip", AppLanguage::source("仅选择当前视角可见的点"));
  connect(mVisibleOnlyAction, &QAction::toggled, mViewport,
          &NativeViewport::setVisibleOnlySelection);

  mClearSelectionAction =
      AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::ClearSelection, palette()),
                  QCoreApplication::translate("Workbench", "清除选择"), this), AppLanguage::source("清除选择"));
  mClearSelectionAction->setShortcut(QKeySequence(Qt::Key_Escape));
  AppLanguage::bind(mClearSelectionAction, "toolTip", AppLanguage::source("清除选择 (Esc)"));
  connect(mClearSelectionAction, &QAction::triggered, mViewport,
          &NativeViewport::clearSelection);

  mInvertSelectionAction =
      AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::InvertSelection, palette()),
                  QCoreApplication::translate("Workbench", "反选"), this), AppLanguage::source("反选"));
  mInvertSelectionAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+I")));
  AppLanguage::bind(mInvertSelectionAction, "toolTip", AppLanguage::source("反选未删除的点 (Ctrl+I)"));
  connect(mInvertSelectionAction, &QAction::triggered, mViewport,
          &NativeViewport::invertSelection);

  mDeleteSelectionAction =
      AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::Delete, palette()),
                  QCoreApplication::translate("Workbench", "删除所选"), this), AppLanguage::source("删除所选"));
  mDeleteSelectionAction->setShortcut(QKeySequence::Delete);
  AppLanguage::bind(mDeleteSelectionAction, "toolTip", AppLanguage::source("删除所选点 (Delete)"));
  connect(mDeleteSelectionAction, &QAction::triggered, mViewport,
          &NativeViewport::deleteSelection);

  mUndoEditAction = AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::Undo, palette()),
                                QCoreApplication::translate("Workbench", "撤销编辑"), this), AppLanguage::source("撤销编辑"));
  mUndoEditAction->setObjectName(QStringLiteral("undoEditAction"));
  mUndoEditAction->setShortcut(QKeySequence::Undo);
  AppLanguage::bind(mUndoEditAction, "toolTip", AppLanguage::source("撤销上一次编辑 (Ctrl+Z)"));
  connect(mUndoEditAction, &QAction::triggered, mViewport,
          &NativeViewport::undoEdit);

  mRedoEditAction = AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::Redo, palette()),
                                QCoreApplication::translate("Workbench", "重做编辑"), this), AppLanguage::source("重做编辑"));
  mRedoEditAction->setObjectName(QStringLiteral("redoEditAction"));
  mRedoEditAction->setShortcut(QKeySequence::Redo);
  AppLanguage::bind(mRedoEditAction, "toolTip", AppLanguage::source("重做上一次编辑 (Ctrl+Y)"));
  connect(mRedoEditAction, &QAction::triggered, mViewport,
          &NativeViewport::redoEdit);

  mExportModelAction = AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::ExportModel, palette()), {}, this),
      AppLanguage::source("导出模型..."));
  mExportModelAction->setObjectName(QStringLiteral("exportModelAction"));
  mExportModelAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+E")));
  AppLanguage::bind(mExportModelAction, "toolTip", AppLanguage::source("导出模型文件（PLY / SPZ / GLB / OBJ / STL / XYZ / CSV），独立于保存工程 (Ctrl+E)"));
  connect(mExportModelAction, &QAction::triggered, this, &MainWindow::exportModel);

  mExportCropAction =
      AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::Crop, palette()),
                  QCoreApplication::translate("Workbench", "裁剪另存为..."), this), AppLanguage::source("裁剪另存为..."));
  mExportCropAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+S")));
  mSourceCloudCropAction=AppLanguage::text(new QAction(workbenchIcon(WorkbenchIconId::Crop,palette()),{},this),AppLanguage::source("原始点云分块裁剪…"));
  mSourceCloudCropAction->setObjectName(QStringLiteral("sourceCloudCropAction"));
  AppLanguage::bind(mSourceCloudCropAction,"toolTip",AppLanguage::source("从完整原始点云提取裁剪框或网格；不使用视口抽样点。"));
  connect(mSourceCloudCropAction,&QAction::triggered,this,&MainWindow::openSourceCloudCrop);
  AppLanguage::bind(mExportCropAction, "toolTip", AppLanguage::source("按原始顶点索引无损导出裁剪 PLY"));
  connect(mExportCropAction, &QAction::triggered, this,
          &MainWindow::exportCroppedScene);

  mExportCoordinateReportAction =
      AppLanguage::text(new QAction(QCoreApplication::translate("Workbench", "导出坐标与尺寸报告..."), this), AppLanguage::source("导出坐标与尺寸报告..."));
  mExportCoordinateReportAction->setObjectName(
      QStringLiteral("exportCoordinateReportAction"));
  AppLanguage::bind(mExportCoordinateReportAction, "toolTip", AppLanguage::source("导出原始坐标范围、中心、尺寸、单位、CRS 与显示偏移"));
  connect(mExportCoordinateReportAction, &QAction::triggered, this,
          &MainWindow::exportCoordinateReport);
  mReloadModelMetadataAction = AppLanguage::text(new QAction(this),AppLanguage::source("重新读取模型尺度与相机信息"));
  mReloadModelMetadataAction->setObjectName(QStringLiteral("reloadModelMetadataAction"));
  AppLanguage::bind(mReloadModelMetadataAction,"toolTip",AppLanguage::source("重读当前模型的校验和、尺度记录和相机轨迹；保留模型变换与选择，不重启训练"));
  connect(mReloadModelMetadataAction,&QAction::triggered,this,[this] {
    mViewport->refreshActiveSceneMetadata();
  });

  mViewportGridSettingsAction = AppLanguage::text(
      new QAction(this), AppLanguage::source("网格设置"));
  mViewportGridSettingsAction->setObjectName(
      QStringLiteral("viewportGridSettingsAction"));
  setWorkbenchActionIcon(mViewportGridSettingsAction,
                         WorkbenchIconId::Settings, palette());
  connect(mViewportGridSettingsAction, &QAction::triggered, this,
          &MainWindow::showViewportGridSettings);
  mViewportDetailsAction = AppLanguage::text(
      new QAction(this), AppLanguage::source("视口详情"));
  mViewportDetailsAction->setObjectName(
      QStringLiteral("viewportDetailsAction"));
  setWorkbenchActionIcon(mViewportDetailsAction,
                         WorkbenchIconId::Info, palette());
  connect(mViewportDetailsAction, &QAction::triggered, this,
          &MainWindow::showViewportDetails);

  mReferencePlaneActionGroup = new QActionGroup(this);
  mReferencePlaneActionGroup->setExclusive(true);
  mModelBasePlaneAction =
      AppLanguage::text(new QAction(this), AppLanguage::source("原始场景底部（固定）"));
  mModelBasePlaneAction->setObjectName(
      QStringLiteral("modelBaseReferencePlaneAction"));
  mModelBasePlaneAction->setCheckable(true);
  AppLanguage::bind(mModelBasePlaneAction, "toolTip",
                    AppLanguage::source("以整组场景未经编辑的源模型范围确定固定基准面。选择、移动、旋转和缩放不改变基准面；新增、移除或替换源模型时重新计算。"));
  mWorldZeroPlaneAction = AppLanguage::text(new QAction(QCoreApplication::translate("Workbench", "世界坐标 Z=0"), this), AppLanguage::source("世界坐标 Z=0"));
  mWorldZeroPlaneAction->setObjectName(
      QStringLiteral("worldZeroReferencePlaneAction"));
  mWorldZeroPlaneAction->setCheckable(true);
  mReferencePlaneActionGroup->addAction(mModelBasePlaneAction);
  mReferencePlaneActionGroup->addAction(mWorldZeroPlaneAction);
  const bool useWorldZero =
      QSettings()
          .value(QStringLiteral("view/referencePlane"),
                 QStringLiteral("modelBase"))
          .toString() == QStringLiteral("worldZero");
  mModelBasePlaneAction->setChecked(!useWorldZero);
  mWorldZeroPlaneAction->setChecked(useWorldZero);
  mViewport->setReferencePlaneMode(
      useWorldZero ? NativeViewport::ReferencePlaneMode::WorldZero
                   : NativeViewport::ReferencePlaneMode::ModelBase);
  connect(mReferencePlaneActionGroup, &QActionGroup::triggered, this,
          [this](QAction *action) {
            const bool worldZero = action == mWorldZeroPlaneAction;
            mViewport->setReferencePlaneMode(
                worldZero ? NativeViewport::ReferencePlaneMode::WorldZero
                          : NativeViewport::ReferencePlaneMode::ModelBase);
            QSettings().setValue(QStringLiteral("view/referencePlane"),
                                 worldZero ? QStringLiteral("worldZero")
                                           : QStringLiteral("modelBase"));
          });

  connect(mEditModeActionGroup, &QActionGroup::triggered, this,
          [this]() { updateEditActions(); });

  updateEditActions();

  auto *exitAction = AppLanguage::text(new QAction(QCoreApplication::translate("Workbench", "退出"), this), AppLanguage::source("退出"));
  exitAction->setShortcut(QKeySequence::Quit);
  connect(exitAction, &QAction::triggered, this, &QWidget::close);
  exitAction->setObjectName(QStringLiteral("exitAction"));

  auto *resetLayoutAction = AppLanguage::text(new QAction(QCoreApplication::translate("Workbench", "重置工作区布局"), this), AppLanguage::source("重置工作区布局"));
  connect(resetLayoutAction, &QAction::triggered, this,
          &MainWindow::resetDockLayout);
  resetLayoutAction->setObjectName(QStringLiteral("resetLayoutAction"));

  addAction(mNewProjectAction);
  addAction(mOpenProjectAction);
  addAction(mSaveAsAction);
  addAction(environmentAction);
  addAction(resetCameraAction);
  addAction(exitAction);
  addAction(resetLayoutAction);
}

void MainWindow::createMenus() {
  AppLanguage::bind(menuBar(), "accessibleDescription",
                    AppLanguage::source("按 F10 打开主菜单，使用方向键导航，按 Esc 返回。"));
  QMenu *fileMenu = AppLanguage::text(menuBar()->addMenu(QCoreApplication::translate("Workbench", "文件")), AppLanguage::source("文件"), "title");
  fileMenu->addAction(actions().at(0));
  fileMenu->addAction(actions().at(1));
  fileMenu->addSeparator();
  fileMenu->addAction(mSaveAction);
  fileMenu->addAction(mSaveAsAction);
  fileMenu->addAction(mExportModelAction);
  fileMenu->addAction(mRecoveryCenterAction);
  fileMenu->addAction(mSnapshotHistoryAction);
  fileMenu->addSeparator();
  fileMenu->addAction(mConfigureBackupAction);
  fileMenu->addAction(mExternalBackupsAction);
  fileMenu->addSeparator();
  fileMenu->addAction(mImportDatasetAction);
  fileMenu->addAction(mImportDatasetDirectoryAction);
  fileMenu->addAction(mImportCameraDatasetAction);
  fileMenu->addAction(mAttachDatasetAction);
  fileMenu->addAction(mImportSceneAction);
  fileMenu->addAction(mImportTextColumnsAction);
  QMenu *fileCleanupMenu = AppLanguage::text(fileMenu->addMenu(QCoreApplication::translate("Workbench", "清理")), AppLanguage::source("清理"), "title");
  fileCleanupMenu->addAction(mClearDatasetAction);
  fileCleanupMenu->addAction(mClearReconstructionAction);
  fileCleanupMenu->addAction(mClearSceneAction);
  fileCleanupMenu->addAction(mClearTasksAction);
  fileMenu->addSeparator();
  fileMenu->addAction(actions().at(5));

  QMenu *editMenu = AppLanguage::text(menuBar()->addMenu(QCoreApplication::translate("Workbench", "编辑")), AppLanguage::source("编辑"), "title");
  editMenu->addAction(mUndoEditAction);
  editMenu->addAction(mRedoEditAction);
  editMenu->addAction(mEditHistoryDock->toggleViewAction());
  editMenu->addSeparator();
  editMenu->addAction(mClearSelectionAction);
  editMenu->addAction(mInvertSelectionAction);
  editMenu->addAction(mDeleteSelectionAction);

  QMenu *workflowMenu = AppLanguage::text(menuBar()->addMenu(QCoreApplication::translate("Workbench", "工作流")), AppLanguage::source("工作流"), "title");
  workflowMenu->addAction(mImportDatasetAction);
  workflowMenu->addAction(mImportDatasetDirectoryAction);
  auto *prepareCameras = AppLanguage::text(new QAction(workflowMenu),
      AppLanguage::source("准备已知相机去畸变…"));
  prepareCameras->setObjectName(QStringLiteral("cameraUndistortAction"));
  workflowMenu->addAction(prepareCameras);
  connect(prepareCameras, &QAction::triggered, this, [this] {
    showCameraUndistortDialog(this, mWorkspace.rootPath());
  });
  workflowMenu->addAction(mImportCameraDatasetAction);
  QMenu *workflowCleanupMenu =
      AppLanguage::text(workflowMenu->addMenu(QCoreApplication::translate("Workbench", "清理")), AppLanguage::source("清理"), "title");
  workflowCleanupMenu->addAction(mClearDatasetAction);
  workflowCleanupMenu->addAction(mClearReconstructionAction);
  workflowCleanupMenu->addAction(mClearSceneAction);
  workflowCleanupMenu->addAction(mClearTasksAction);
  workflowMenu->addSeparator();
  workflowMenu->addAction(actions().at(3));
  workflowMenu->addSeparator();
  workflowMenu->addAction(mReconstructAction);
  workflowMenu->addAction(mTrainAction);
  workflowMenu->addAction(mGenerateMeshAction);
  addDescribedMenuAction(workflowMenu, mPauseTrainingAction);
  addDescribedMenuAction(workflowMenu, mResumeTrainingAction);
  workflowMenu->addAction(mGenerationHistoryAction);
  workflowMenu->addAction(mExistingTrainingAction);
  auto *qualityComparison = AppLanguage::text(workflowMenu->addAction(
      QCoreApplication::translate("Workbench", "质量对照…")), AppLanguage::source("质量对照…"));
  qualityComparison->setObjectName(QStringLiteral("qualityComparisonAction"));
  connect(qualityComparison, &QAction::triggered, this, &MainWindow::showQualityComparison);
  addWorkbenchDepthPairAction(workflowMenu, this, [this] { return mWorkspace.rootPath(); });
  auto *scaleConstraints = AppLanguage::text(workflowMenu->addAction(
      QCoreApplication::translate("Workbench", "相机数据集定尺度与对齐…")), AppLanguage::source("相机数据集定尺度与对齐…"));
  scaleConstraints->setObjectName(QStringLiteral("scaleConstraintsAction"));
  connect(scaleConstraints, &QAction::triggered, this, [this] { showScaleConstraints(false); });
  auto *initialization = AppLanguage::text(workflowMenu->addAction(
      QCoreApplication::translate("Workbench", "相机数据集初始化与检查…")), AppLanguage::source("相机数据集初始化与检查…"));
  initialization->setObjectName(QStringLiteral("initializationAction"));
  connect(initialization, &QAction::triggered, this, &MainWindow::showInitialization);
  auto *modelScale = AppLanguage::text(workflowMenu->addAction(
      QCoreApplication::translate("Workbench", "当前模型定尺度…")), AppLanguage::source("当前模型定尺度…"));
  modelScale->setObjectName(QStringLiteral("modelScaleConstraintsAction"));
  connect(modelScale, &QAction::triggered, this, [this] { showScaleConstraints(true); });
  auto *batch = AppLanguage::text(workflowMenu->addAction(
      QCoreApplication::translate("Workbench", "批量训练…")), AppLanguage::source("批量训练…"));
  batch->setObjectName(QStringLiteral("trainingBatchAction"));
  connect(batch, &QAction::triggered, this, &MainWindow::showTrainingBatch);
  workflowMenu->addAction(mStopAction);

  QMenu *sceneMenu = AppLanguage::text(menuBar()->addMenu(QCoreApplication::translate("Workbench", "场景")), AppLanguage::source("场景"), "title");
  sceneMenu->addAction(mImportSceneAction);
  sceneMenu->addAction(actions().at(4));
  sceneMenu->addAction(mFindModelAction);
  sceneMenu->addSeparator();
  sceneMenu->addAction(mShowSelectedModelsAction);
  sceneMenu->addAction(mHideSelectedModelsAction);
  sceneMenu->addAction(mIsolateSelectedModelsAction);
  sceneMenu->addAction(mShowAllModelsAction);
  sceneMenu->addAction(mE57IntensityAction);
  sceneMenu->addAction(mTextIntensityAction);
  sceneMenu->addSeparator();
  sceneMenu->addAction(mInspectAction);
  sceneMenu->addAction(mMoveModelAction);
  sceneMenu->addAction(mRotateModelAction);
  sceneMenu->addAction(mScaleModelAction);
  sceneMenu->addAction(mRectangleAction);
  sceneMenu->addAction(mLassoAction);
  sceneMenu->addAction(mBrushAction);
  sceneMenu->addAction(mVisibleOnlyAction);
  sceneMenu->addSeparator();
  sceneMenu->addAction(mExportCropAction);
  sceneMenu->addAction(mSourceCloudCropAction);
  sceneMenu->addAction(mExportModelAction);
  sceneMenu->addAction(mExportCoordinateReportAction);
  sceneMenu->addAction(mReloadModelMetadataAction);

  QMenu *viewMenu = AppLanguage::text(menuBar()->addMenu(QCoreApplication::translate("Workbench", "视图")), AppLanguage::source("视图"), "title");
  viewMenu->addAction(WindowUi::fullScreenAction(this));
  viewMenu->addSeparator();
  viewMenu->addAction(mLockEditToolsAction);
  viewMenu->addAction(mObservationTrackballAction);
  auto *tightBounds = AppLanguage::text(viewMenu->addAction(QString()),
      AppLanguage::source("紧致包围盒"));
  tightBounds->setObjectName(QStringLiteral("tightSelectionBoundsAction"));
  setWorkbenchActionIcon(tightBounds, WorkbenchIconId::FitView, palette());
  tightBounds->setCheckable(true);
  tightBounds->setChecked(QSettings().value(QStringLiteral("view/tightSelectionBounds"), false).toBool());
  AppLanguage::bind(tightBounds, "toolTip", AppLanguage::source(
      "仅缩紧选框，不裁剪模型。按各轴约 1%～99% 的点中心范围显示。\n不足 100 个点或仅有预览时使用完整框。"));
  mViewport->setTightSelectionBounds(tightBounds->isChecked());
  connect(tightBounds, &QAction::toggled, this, [this](bool enabled) {
    mViewport->setTightSelectionBounds(enabled);
    QSettings().setValue(QStringLiteral("view/tightSelectionBounds"), enabled);
  });
  auto *zoomToCursorAction = AppLanguage::text(viewMenu->addAction(QString()),
      AppLanguage::source("缩放到光标"));
  zoomToCursorAction->setObjectName(QStringLiteral("zoomToCursorAction"));
  setWorkbenchActionIcon(zoomToCursorAction, WorkbenchIconId::Zoom, palette());
  zoomToCursorAction->setCheckable(true);
  mViewport->setZoomToCursorEnabled(QSettings().value(QStringLiteral("view/zoomToCursor"), true).toBool());
  zoomToCursorAction->setChecked(mViewport->zoomToCursorEnabled());
  AppLanguage::bind(zoomToCursorAction, "toolTip", AppLanguage::source("滚轮围绕光标在视点目标平面上的位置缩放；关闭后围绕视图中心缩放。立即生效并记住选择，不修改模型坐标。"));
  connect(zoomToCursorAction, &QAction::toggled, this, [this](const bool enabled) {
    mViewport->setZoomToCursorEnabled(enabled);
    QSettings().setValue(QStringLiteral("view/zoomToCursor"), enabled);
  });
  viewMenu->addAction(mTaskPreviewAction);
  viewMenu->addAction(mPausePreviewAction);
  auto *lichtFeldPreview = AppLanguage::text(viewMenu->addAction(QString()),
      AppLanguage::source("LichtFeld 训练预览投影（实验）"));
  lichtFeldPreview->setObjectName(QStringLiteral("lichtFeldTrainingPreviewAction"));
  lichtFeldPreview->setCheckable(true);
  AppLanguage::bind(lichtFeldPreview, "toolTip", AppLanguage::source(
      "仅在本次运行对兼容的 3DGS 训练画面采用 LichtFeld 投影。不改变训练、原场景、导出或 2DGS 表面元显示。"));
  connect(lichtFeldPreview, &QAction::toggled, mViewport, &NativeViewport::setLichtFeldTrainingPreviewEnabled);
  viewMenu->addSeparator();
  viewMenu->addAction(mViewportGridSettingsAction);
  viewMenu->addAction(mViewportDetailsAction);
  auto *showFrameRate = AppLanguage::text(viewMenu->addAction(QString()),
      AppLanguage::source("显示帧率"));
  AppLanguage::bind(showFrameRate, "toolTip", AppLanguage::source(
      "开启后，静止时也会刷新视口并测量帧率。关闭后恢复按需刷新。"));
  showFrameRate->setObjectName(QStringLiteral("showViewportFrameRateAction"));
  showFrameRate->setCheckable(true);
  const auto frameRateKey = QStringLiteral("view/showFrameRate");
  showFrameRate->setChecked(QSettings().value(frameRateKey, true).toBool());
  mViewport->setShowFrameRate(showFrameRate->isChecked());
  connect(showFrameRate, &QAction::toggled, this, [this, frameRateKey](bool visible) {
    mViewport->setShowFrameRate(visible);
    QSettings().setValue(frameRateKey, visible);
  });
  viewMenu->addSeparator();
  auto *languageMenu = AppLanguage::text(viewMenu->addMenu(QCoreApplication::translate("Workbench", "语言 / Language")), AppLanguage::source("语言 / Language"), "title");
  languageMenu->setObjectName(QStringLiteral("languageMenu"));
  setWorkbenchActionIcon(languageMenu->menuAction(), WorkbenchIconId::Globe, palette());
  auto *languageGroup = new QActionGroup(languageMenu);
  languageGroup->setExclusive(true);
  for (const QString &language : AppLanguage::supported()) {
    auto *action = languageMenu->addAction(AppLanguage::displayName(language));
    action->setCheckable(true);
    action->setData(language);
    action->setChecked(language == AppLanguage::current());
    languageGroup->addAction(action);
  }
  connect(languageGroup, &QActionGroup::triggered, this, [this, languageGroup](QAction *action) {
    const QString language = action->data().toString();
    if (!AppLanguage::apply(language)) {
      for (auto *item : languageGroup->actions())
        item->setChecked(item->data().toString() == AppLanguage::current());
      QMessageBox::warning(this, QCoreApplication::translate("Workbench", "语言设置"),
                           QCoreApplication::translate("Workbench", "无法切换语言，请检查语言资源与配置目录的写入权限。"));
      return;
    }
  });
  AppLanguage::onChanged(languageGroup, [languageGroup]() {
    for (auto *item : languageGroup->actions())
      item->setChecked(item->data().toString() == AppLanguage::current());
  });
  auto *appearanceMenu = AppLanguage::text(viewMenu->addMenu(QString()),
      AppLanguage::source("外观"), "title");
  appearanceMenu->setObjectName(QStringLiteral("appearanceMenu"));
  setWorkbenchActionIcon(appearanceMenu->menuAction(), WorkbenchIconId::Settings, palette());
  auto *themeGroup = new QActionGroup(appearanceMenu);
  themeGroup->setExclusive(true);
  auto *automaticTheme = AppLanguage::text(new QAction(appearanceMenu),
      AppLanguage::source("自动（按时间）"));
  automaticTheme->setObjectName(QStringLiteral("automaticThemeAction"));
  automaticTheme->setData(QStringLiteral("auto"));
  automaticTheme->setCheckable(true);
  automaticTheme->setChecked(AppTheme::currentThemeMode() == UiThemeMode::Automatic);
  AppLanguage::bind(automaticTheme, "toolTip", AppLanguage::source("按本机时间自动切换：06:00 至 18:00 前为浅色，其余时间为深色（午夜保持深色）；运行中自动更新并记住选择"));
  addDescribedMenuAction(appearanceMenu, automaticTheme);
  auto *lightTheme = AppLanguage::text(appearanceMenu->addAction(QString()),
      AppLanguage::source("浅色（白天）"));
  lightTheme->setObjectName(QStringLiteral("lightThemeAction"));
  lightTheme->setData(QStringLiteral("light"));
  lightTheme->setCheckable(true);
  lightTheme->setChecked(AppTheme::currentThemeMode() == UiThemeMode::Light);
  AppLanguage::bind(lightTheme, "toolTip", AppLanguage::source("使用白色工作区、灰色工具栏、深色文字与统一浅灰面板及弹窗边界，适合白天观察；立即生效并记住选择"));
  auto *darkTheme = AppLanguage::text(appearanceMenu->addAction(QString()),
      AppLanguage::source("深色（黑夜）"));
  darkTheme->setObjectName(QStringLiteral("darkThemeAction"));
  darkTheme->setData(QStringLiteral("dark"));
  darkTheme->setCheckable(true);
  darkTheme->setChecked(AppTheme::currentThemeMode() == UiThemeMode::Dark);
  AppLanguage::bind(darkTheme, "toolTip", AppLanguage::source("使用深色界面与视口背景，适合夜间观察；立即生效并记住选择"));
  themeGroup->addAction(automaticTheme);
  themeGroup->addAction(lightTheme);
  themeGroup->addAction(darkTheme);
  connect(themeGroup, &QActionGroup::triggered, this, [this](QAction *action) {
    const QString mode = action->data().toString();
    AppTheme::applyThemeMode(*qApp, mode == QStringLiteral("auto")
        ? UiThemeMode::Automatic : (mode == QStringLiteral("light")
        ? UiThemeMode::Light : UiThemeMode::Dark), true);
    refreshThemePresentation();
    refreshAutomaticTheme();
  });
  auto *resourceBudgetAction = AppLanguage::text(viewMenu->addAction(QString()),
      AppLanguage::source("资源预算..."));
  resourceBudgetAction->setObjectName(QStringLiteral("resourceBudgetAction"));
  connect(resourceBudgetAction, &QAction::triggered, this, [this] {
    if (!mResourceBudgetDialog) {
      mResourceBudgetDialog = new ResourceBudgetDialog(mViewport, this);
      mResourceBudgetDialog->setAttribute(Qt::WA_DeleteOnClose);
    }
    mResourceBudgetDialog->show();
    mResourceBudgetDialog->raise();
    mResourceBudgetDialog->activateWindow();
  });
  viewMenu->addSeparator();
  QMenu *renderMenu = AppLanguage::text(viewMenu->addMenu(QCoreApplication::translate("Workbench", "渲染模式")), AppLanguage::source("渲染模式"), "title");
  setWorkbenchActionIcon(renderMenu->menuAction(), WorkbenchIconId::Mesh, palette());
  renderMenu->addAction(mGaussianRenderAction);
  renderMenu->addAction(mMeshRenderAction);
  renderMenu->addAction(mPointRenderAction);
  auto *shMenu = AppLanguage::text(renderMenu->addMenu(QString()),
      AppLanguage::source("球谐显示"), "title");
  shMenu->setObjectName(QStringLiteral("shDisplayMenu"));
  setWorkbenchActionIcon(shMenu->menuAction(), WorkbenchIconId::Gaussians, palette());
  auto *shGroup = new QActionGroup(shMenu);
  shGroup->setExclusive(true);
  mViewport->setMaximumShDegree(QSettings().value(QStringLiteral("view/maximumShDegree"), -1).toInt());
  const QList<const char *> shLabels = {
      AppLanguage::source("自动（源文件阶数）"), AppLanguage::source("SH 0 阶（基础颜色）"),
      AppLanguage::source("SH 1 阶"), AppLanguage::source("SH 2 阶"),
      AppLanguage::source("SH 3 阶"), AppLanguage::source("SH 4 阶")};
  for (int degree = -1; degree <= 4; ++degree) {
    auto *action = AppLanguage::text(shMenu->addAction(QString()), shLabels.at(degree + 1));
    action->setObjectName(QStringLiteral("shDegree%1Action").arg(degree));
    action->setCheckable(true);
    action->setChecked(degree == mViewport->maximumShDegree());
    action->setData(degree);
    shGroup->addAction(action);
  }
  connect(shGroup, &QActionGroup::triggered, this, [this](QAction *action) {
    mViewport->setMaximumShDegree(action->data().toInt());
    QSettings().setValue(QStringLiteral("view/maximumShDegree"), mViewport->maximumShDegree());
  });
  auto *cameraMenu = AppLanguage::text(viewMenu->addMenu(QString()), AppLanguage::source("相机显示"), "title");
  cameraMenu->setObjectName(QStringLiteral("cameraDisplayMenu"));
  cameraMenu->addAction(mShowCamerasAction);
  cameraMenu->addAction(mShowCameraPhotosAction);
  cameraMenu->addAction(mShowCameraLabelsAction);
  cameraMenu->addAction(mShowCameraFrustumsAction);
  cameraMenu->addAction(mShowCameraOrderAction);
  cameraMenu->addSeparator();
  auto &cameraSize = CameraMarkerSettings::instance();
  auto *sizeRow = new QWidgetAction(cameraMenu);
  auto *editor = new QWidget(cameraMenu);
  auto *sizeLayout = new QHBoxLayout(editor);
  sizeLayout->setContentsMargins(10, 3, 8, 3);
  auto *sizeLabel = AppLanguage::text(new QLabel(editor), AppLanguage::source("相机大小"));
  auto *sizeSpin = new QSpinBox(editor);
  sizeSpin->setObjectName(QStringLiteral("cameraMarkerSizeSpin"));
  sizeSpin->setRange(CameraMarkerSettings::minimum, CameraMarkerSettings::maximum);
  sizeSpin->setSingleStep(5); sizeSpin->setSuffix(QStringLiteral(" px"));
  sizeSpin->setValue(cameraSize.size()); sizeSpin->setKeyboardTracking(false);
  sizeLabel->setBuddy(sizeSpin);
  AppLanguage::bind(sizeSpin, "accessibleName", AppLanguage::source("相机大小"));
  AppLanguage::bind(sizeSpin, "toolTip", AppLanguage::source("相机标记的参考大小，默认按机位间距留白。按 Shift + 滚轮调整，不改变视角或标定。"));
  sizeLayout->addWidget(sizeLabel); sizeLayout->addStretch(); sizeLayout->addWidget(sizeSpin);
  sizeRow->setDefaultWidget(editor); cameraMenu->addAction(sizeRow);
  connect(sizeSpin, &QSpinBox::valueChanged, &cameraSize, &CameraMarkerSettings::setSize);
  connect(&cameraSize, &CameraMarkerSettings::sizeChanged, sizeSpin, [sizeSpin](int size) {
    const QSignalBlocker block(sizeSpin); sizeSpin->setValue(size);
  });
  auto *resetCameraSize = AppLanguage::text(cameraMenu->addAction(QString()), AppLanguage::source("恢复默认相机大小"));
  resetCameraSize->setObjectName(QStringLiteral("resetCameraMarkerSizeAction"));
  connect(resetCameraSize, &QAction::triggered, &cameraSize, [] {
    CameraMarkerSettings::instance().setSize(CameraMarkerSettings::standard);
  });
  cameraMenu->addSeparator();
  addCalibratedPhotoMenu(cameraMenu);
  cameraMenu->addAction(mCameraPhotoDock->toggleViewAction());
  QMenu *referencePlaneMenu =
      AppLanguage::text(viewMenu->addMenu(QCoreApplication::translate("Workbench", "基准面网格")), AppLanguage::source("基准面网格"), "title");
  setWorkbenchActionIcon(referencePlaneMenu->menuAction(), WorkbenchIconId::Scene, palette());
  referencePlaneMenu->addAction(mModelBasePlaneAction);
  referencePlaneMenu->addAction(mWorldZeroPlaneAction);
  viewMenu->addSeparator();
  auto *findLayer = AppLanguage::text(new QAction(mProjectTree), AppLanguage::source("查找图层…"));
  findLayer->setObjectName(QStringLiteral("findLayerAction"));
  findLayer->setShortcut(QKeySequence::Find);
  findLayer->setShortcutContext(Qt::WidgetShortcut);
  mProjectTree->addAction(findLayer);
  viewMenu->addAction(findLayer);
  connect(findLayer, &QAction::triggered, this, [this] {
    openLayerFinder(this, mProjectTree, mUiScalePercent, [this](const QModelIndex &index) {
      mProjectDock->show();
      mProjectDock->raise();
      static_cast<SceneTreeWidget *>(mProjectTree)->revealLayer(index);
    });
  });
  viewMenu->addAction(mProjectDock->toggleViewAction());
  viewMenu->addAction(mInspectorDock->toggleViewAction());
  viewMenu->addAction(mTaskDock->toggleViewAction());
  viewMenu->addAction(mEditHistoryDock->toggleViewAction());
  viewMenu->addSeparator();
  viewMenu->addAction(actions().at(6));

  QMenu *displayMenu = AppLanguage::text(viewMenu->addMenu(QCoreApplication::translate("Workbench", "显示与适配")), AppLanguage::source("显示与适配"), "title");
  displayMenu->setObjectName(QStringLiteral("displaySettingsMenu"));
  setWorkbenchActionIcon(displayMenu->menuAction(), WorkbenchIconId::Settings, palette());
  mAutoScaleAction =
      AppLanguage::text(displayMenu->addAction(QCoreApplication::translate("Workbench", "自动适配界面（推荐）")), AppLanguage::source("自动适配界面（推荐）"));
  mAutoScaleAction->setObjectName(QStringLiteral("autoUiScaleAction"));
  mAutoScaleAction->setCheckable(true);
  mAutoScaleAction->setChecked(mAutomaticUiScale);
  AppLanguage::bind(mAutoScaleAction, "toolTip", AppLanguage::source("根据当前屏幕和窗口分辨率自动调整文字、控件与图标"));
  connect(mAutoScaleAction, &QAction::triggered, this,
          [this]() { setAutomaticUiScale(true, true); });

  QMenu *scaleMenu = AppLanguage::text(displayMenu->addMenu(QCoreApplication::translate("Workbench", "手动界面比例")), AppLanguage::source("手动界面比例"), "title");
  setWorkbenchActionIcon(scaleMenu->menuAction(), WorkbenchIconId::Zoom, palette());
  mScaleActionGroup = new QActionGroup(this);
  mScaleActionGroup->setExclusive(true);
  const QList<int> scales = {90, 100, 110, 125, 150};
  for (const int scale : scales) {
    auto *action = scaleMenu->addAction(QStringLiteral("%1%").arg(scale));
    action->setCheckable(true);
    action->setData(scale);
    action->setChecked(!mAutomaticUiScale && scale == mUiScalePercent);
    mScaleActionGroup->addAction(action);
  }
  connect(mScaleActionGroup, &QActionGroup::triggered, this,
          [this](QAction *action) {
            mAutomaticUiScale = false;
            AppTheme::saveScaleMode(UiScaleMode::Manual);
            applyUiScale(action->data().toInt(), true);
          });

  displayMenu->addSeparator();
  QMenu *resolutionMenu = AppLanguage::text(displayMenu->addMenu(QCoreApplication::translate("Workbench", "窗口分辨率")), AppLanguage::source("窗口分辨率"), "title");
  setWorkbenchActionIcon(resolutionMenu->menuAction(), WorkbenchIconId::FullScreen, palette());
  auto *fitWindowAction =
      AppLanguage::text(resolutionMenu->addAction(QCoreApplication::translate("Workbench", "适合当前屏幕（自动）")), AppLanguage::source("适合当前屏幕（自动）"));
  fitWindowAction->setObjectName(QStringLiteral("fitWindowToScreenAction"));
  connect(fitWindowAction, &QAction::triggered, this,
          &MainWindow::fitWindowToScreen);

  resolutionMenu->addSeparator();
  const QList<QSize> resolutions = {QSize(1280, 720), QSize(1600, 900),
                                    QSize(1920, 1080), QSize(2560, 1440)};
  for (const QSize &resolution : resolutions) {
    auto *action = resolutionMenu->addAction(QStringLiteral("%1 × %2")
                                                 .arg(resolution.width())
                                                 .arg(resolution.height()));
    action->setObjectName(QStringLiteral("windowResolution%1x%2Action")
                              .arg(resolution.width())
                              .arg(resolution.height()));
    action->setData(resolution);
    connect(action, &QAction::triggered, this,
            [this, resolution]() { applyWindowResolution(resolution); });
  }

  QMenu *helpMenu = AppLanguage::text(menuBar()->addMenu(QCoreApplication::translate("Workbench", "帮助")), AppLanguage::source("帮助"), "title");
  installNativeUpdateUi(helpMenu, this);
  if (auto *updateAction = findChild<QAction *>(QStringLiteral("nativeUpdateAction")))
    setWorkbenchActionIcon(updateAction, WorkbenchIconId::Refresh, palette());
  auto *aboutAction =
      AppLanguage::text(helpMenu->addAction(QCoreApplication::translate("Workbench", "关于 Gaussian Splatting Workbench")), AppLanguage::source("关于 Gaussian Splatting Workbench"));
  aboutAction->setObjectName(QStringLiteral("aboutWorkbenchAction"));
  setWorkbenchActionIcon(aboutAction, WorkbenchIconId::Info, palette());
  connect(aboutAction, &QAction::triggered, this, [this]() {
    QMessageBox::about(
        this, QCoreApplication::translate("Workbench", "关于 Gaussian Splatting Workbench"),
        QCoreApplication::translate("Workbench", "<b>Gaussian Splatting Workbench %1 Native Preview</b><br>"
            "高斯场景研究工作台<br><br>"
            "Qt 6 原生桌面架构，构建日期 %2。<br>"
            "原生主程序：GPL-3.0-or-later；不提供任何担保。<br>"
            "Blender 操作柄几何保留原始 GPL 版权声明。<br>"
            "第三方训练组件保留各自许可。完整许可见安装目录 COPYING 和 native/LICENSE.md。<br>"
            "对应源码及构建材料随安装包提供于 source 目录。")
            .arg(QStringLiteral(GSW_VERSION), QStringLiteral(GSW_RELEASE_DATE)));
  });
}

void MainWindow::createToolBars() {
  auto *mainToolbar = AppLanguage::text(addToolBar(QCoreApplication::translate("Workbench", "主工具")), AppLanguage::source("主工具"), "windowTitle");
  mainToolbar->setObjectName(QStringLiteral("mainToolbar"));
  mainToolbar->setMovable(false);
  mainToolbar->setToolButtonStyle(Qt::ToolButtonIconOnly);
  mainToolbar->addAction(actions().at(0));
  mainToolbar->addAction(actions().at(1));
  mainToolbar->addAction(mSaveAction);
  mainToolbar->addAction(mExportModelAction);
  auto *exportButton = qobject_cast<QToolButton *>(mainToolbar->widgetForAction(mExportModelAction));
  exportButton->setObjectName(QStringLiteral("exportModelButton"));
  exportButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  mainToolbar->addSeparator();
  mainToolbar->addAction(mImportDatasetAction);
  mainToolbar->addAction(mImportSceneAction);
  mainToolbar->addSeparator();
  mainToolbar->addAction(mReconstructAction);
  mainToolbar->addAction(mTrainAction);
  mainToolbar->addAction(mGenerateMeshAction);
  auto *meshButton = qobject_cast<QToolButton *>(mainToolbar->widgetForAction(mGenerateMeshAction));
  meshButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  mainToolbar->addAction(mPauseTrainingAction);
  mainToolbar->addAction(mResumeTrainingAction);
  mainToolbar->addAction(mStopAction);

  addToolBarBreak(Qt::TopToolBarArea);
  auto *render = new SceneToolBar(this);
  mRenderToolbar = AppLanguage::text(render, AppLanguage::source("渲染模式"), "windowTitle");
  addToolBar(render);
  mRenderToolbar->setObjectName(QStringLiteral("renderToolbar"));
  mRenderToolbar->setMovable(false);
  mRenderToolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  mRenderToolbar->addAction(mGaussianRenderAction);
  mRenderToolbar->addAction(mMeshRenderAction);
  mRenderToolbar->addAction(mPointRenderAction);
  mRenderToolbar->addAction(mE57IntensityAction);
  mRenderToolbar->addAction(mTextIntensityAction);
  // Use ordinary toolbar actions so Qt can also expose them in overflow.
  auto *shAction = findChild<QMenu *>(QStringLiteral("shDisplayMenu"))->menuAction();
  AppLanguage::bind(shAction, "toolTip", AppLanguage::source("即时切换高斯球谐显示阶数（最高不超过源数据）。降低阶数可减少着色开销，不修改模型或导出数据；无可用 SH 时显示基础颜色。"));
  mRenderToolbar->addAction(shAction);
  auto *shButton = qobject_cast<QToolButton *>(mRenderToolbar->widgetForAction(shAction));
  shButton->setObjectName(QStringLiteral("shDisplayButton"));
  shButton->setPopupMode(QToolButton::InstantPopup);
  mRenderToolbar->addSeparator();
  mRenderToolbar->addAction(mShowCamerasAction);
  mRenderToolbar->addAction(mShowCalibratedPhotoAction);
  auto *photo = qobject_cast<QToolButton *>(mRenderToolbar->widgetForAction(mShowCalibratedPhotoAction));
  photo->setObjectName(QStringLiteral("calibratedPhotoToolbarButton"));
  photo->setPopupMode(QToolButton::MenuButtonPopup);
  photo->setMenu(findChild<QMenu *>(QStringLiteral("calibratedPhotoMenu")));
  AppLanguage::bind(photo, "accessibleName", AppLanguage::source("显示照片"));
  mRenderToolbar->addAction(mTaskPreviewAction);
  mRenderToolbar->addAction(mPausePreviewAction);
  render->setFoldOrder({mShowCalibratedPhotoAction, mPausePreviewAction, mTaskPreviewAction,
                        mShowCamerasAction});

  auto *selection = new SceneToolBar(this);
  mSelectionToolbar = AppLanguage::text(selection, AppLanguage::source("选择模式"), "windowTitle");
  addToolBar(selection);
  mSelectionToolbar->setObjectName(QStringLiteral("selectionToolbar"));
  mSelectionToolbar->setMovable(false);
  mSelectionToolbar->setToolButtonStyle(Qt::ToolButtonIconOnly);
  mSelectionToolbar->addAction(mInspectAction);
  mSelectionToolbar->addAction(mLockEditToolsAction);
  mSelectionToolbar->addAction(mObservationTrackballAction);
  mSelectionToolbar->addAction(mFindModelAction);
  mSelectionToolbar->addSeparator();
  mSelectionToolbar->addAction(mRectangleAction);
  mSelectionToolbar->addAction(mLassoAction);
  mSelectionToolbar->addAction(mBrushAction);
  mSelectionToolbar->addAction(mVisibleOnlyAction);
  // Keep full translated action names and tooltips even in compact mode.
  for (QAction *action : {mLockEditToolsAction, mVisibleOnlyAction})
    if (auto *button = qobject_cast<QToolButton *>(mSelectionToolbar->widgetForAction(action)))
      button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  mSelectionToolbar->addSeparator();
  selection->setFoldOrder({mVisibleOnlyAction, mLockEditToolsAction});
  mBrushRadiusSpin = new QSpinBox(mSelectionToolbar);
  mBrushRadiusSpin->setObjectName(QStringLiteral("brushRadiusSpin"));
  AppLanguage::bind(mBrushRadiusSpin, "accessibleName", AppLanguage::source("笔刷半径"));
  mBrushRadiusSpin->setRange(4, 256);
  mBrushRadiusSpin->setSingleStep(4);
  mBrushRadiusSpin->setSuffix(QStringLiteral(" px"));
  mBrushRadiusSpin->setKeyboardTracking(false);
  mBrushRadiusSpin->setMinimumWidth(86);
  mBrushRadiusSpin->setMaximumWidth(110);
  const int savedBrushRadius = std::clamp(
      QSettings().value(QStringLiteral("selection/brushRadius"), 32).toInt(), 4,
      256);
  mBrushRadiusSpin->setValue(savedBrushRadius);
  mViewport->setBrushRadius(savedBrushRadius);
  connect(mBrushRadiusSpin, &QSpinBox::valueChanged, this,
          [this](const int radius) {
            mViewport->setBrushRadius(radius);
            QSettings().setValue(QStringLiteral("selection/brushRadius"),
                                 radius);
          });
  auto *radiusAction = new BrushRadiusAction(mBrushRadiusSpin, mSelectionToolbar);
  radiusAction->setObjectName(QStringLiteral("brushRadiusAction"));
  AppLanguage::bind(radiusAction, "text", AppLanguage::source("笔刷半径"));
  mSelectionToolbar->addAction(radiusAction);

  mEditToolbar = AppLanguage::text(addToolBar(QCoreApplication::translate("Workbench", "编辑操作")), AppLanguage::source("编辑操作"), "windowTitle");
  mEditToolbar->setObjectName(QStringLiteral("editToolbar"));
  mEditToolbar->setMovable(false);
  mEditToolbar->setToolButtonStyle(Qt::ToolButtonIconOnly);
  mEditToolbar->addAction(mClearSelectionAction);
  mEditToolbar->addAction(mInvertSelectionAction);
  mEditToolbar->addAction(mDeleteSelectionAction);
  mEditToolbar->addSeparator();
  mEditToolbar->addAction(mUndoEditAction);
  mEditToolbar->addAction(mRedoEditAction);
  mEditToolbar->addAction(mEditHistoryDock->toggleViewAction());
  mEditToolbar->addAction(mExportCropAction);

  mRenderToolbar->hide();
  mSelectionToolbar->hide();
  mEditToolbar->hide();
}

namespace {
QString editDescription(const NativeViewport::EditSummary &edit) {
  using Kind = NativeViewport::EditKind;
  QString action;
  switch (edit.kind) {
  case Kind::DeletePoints:
    action = QCoreApplication::translate("Workbench", "删除 %1 个点")
                 .arg(QLocale(AppLanguage::current()).toString(qlonglong(edit.points)));
    break;
  case Kind::SavedDeletion:
    action = QCoreApplication::translate("Workbench", "已保存的删点（合并）：%1 个点")
                 .arg(QLocale(AppLanguage::current()).toString(qlonglong(edit.points)));
    break;
  case Kind::Move: action = QCoreApplication::translate("Workbench", "移动模型"); break;
  case Kind::Rotate: action = QCoreApplication::translate("Workbench", "旋转模型"); break;
  case Kind::Scale: action = QCoreApplication::translate("Workbench", "缩放模型"); break;
  }
  if (edit.models.size() > 1)
    action = QCoreApplication::translate("Workbench", "%1（%2 个模型）").arg(action).arg(edit.models.size());
  return action + QStringLiteral(" · ") + edit.models.join(QStringLiteral(", "));
}

WorkbenchIconId editIcon(NativeViewport::EditKind kind) {
  using Kind = NativeViewport::EditKind;
  switch (kind) {
  case Kind::DeletePoints:
  case Kind::SavedDeletion: return WorkbenchIconId::Delete;
  case Kind::Move: return WorkbenchIconId::Move;
  case Kind::Rotate: return WorkbenchIconId::Rotate;
  case Kind::Scale: return WorkbenchIconId::Scale;
  }
  return WorkbenchIconId::Logs;
}
} // namespace

void MainWindow::createEditHistoryDock() {
  mEditHistoryDock = AppLanguage::text(new QDockWidget(this), AppLanguage::source("编辑历史"), "windowTitle");
  mEditHistoryDock->setObjectName(QStringLiteral("editHistoryDock"));
  installDockTitleBar(mEditHistoryDock, mUiScalePercent);
  auto *toggle = mEditHistoryDock->toggleViewAction();
  toggle->setObjectName(QStringLiteral("editHistoryAction"));
  setWorkbenchActionIcon(toggle, WorkbenchIconId::Logs, palette());
  AppLanguage::bind(toggle, "toolTip", AppLanguage::source("显示或隐藏编辑历史"));
  // Wrapped history labels must not force the project tree and task table
  // out of a short window. Keep the full list and help reachable by scrolling.
  auto *scroll = new QScrollArea(mEditHistoryDock);
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  auto *body = new QWidget(scroll);
  auto *layout = new QVBoxLayout(body);
  layout->setContentsMargins(6, 5, 6, 6);
  layout->setSpacing(4);
  mEditHistoryPosition = new QLabel(body);
  mEditHistoryPosition->setTextFormat(Qt::PlainText);
  mEditHistoryPosition->setWordWrap(true);
  mEditHistoryList = new QListWidget(body);
  mEditHistoryList->setObjectName(QStringLiteral("editHistoryList"));
  AppLanguage::bind(mEditHistoryList, "accessibleName", AppLanguage::source("编辑历史"));
  mEditHistoryList->setSelectionMode(QAbstractItemView::SingleSelection);
  mEditHistoryList->setUniformItemSizes(true);
  mEditHistoryList->setTextElideMode(Qt::ElideMiddle);
  mEditHistoryList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  layout->addWidget(mEditHistoryPosition);
  layout->addWidget(mEditHistoryList, 1);
  auto *help = AppLanguage::text(new QLabel(body),
      AppLanguage::source("选择一步回到当时的状态。新编辑会清除之后的记录。"));
  help->setWordWrap(true);
  layout->addWidget(help);
  scroll->setWidget(body);
  mEditHistoryDock->setWidget(scroll);
  addDockWidget(Qt::LeftDockWidgetArea, mEditHistoryDock);
  mEditHistoryDock->hide();
  connect(mEditHistoryList, &QListWidget::currentRowChanged, this, [this](int row) {
    if (row < 0 || row == mViewport->editHistoryPosition()) return;
    if (!mEditHistoryList->isEnabled() || !mViewport->goToEdit(row)) updateEditActions();
  });
  connect(mViewport, &NativeViewport::editHistoryNavigated,
          this, &MainWindow::showEditHistoryFeedback);
}

void MainWindow::showEditHistoryFeedback(qsizetype from, qsizetype to) {
  const auto entries = mViewport->editHistory();
  mEditFeedbackOrigin = from;
  if (from == to + 1 && to < entries.size())
    mEditHistoryFeedback = QCoreApplication::translate("Workbench", "已撤销：%1").arg(editDescription(entries.at(to)));
  else if (to == from + 1 && from < entries.size())
    mEditHistoryFeedback = QCoreApplication::translate("Workbench", "已重做：%1").arg(editDescription(entries.at(from)));
  else
    mEditHistoryFeedback = QCoreApplication::translate("Workbench", "已回到第 %1 步，共 %2 步").arg(to).arg(entries.size());
  statusBar()->showMessage(mEditHistoryFeedback, 3000);
}

void MainWindow::updateEditHistory(bool interactive) {
  if (!mEditHistoryList) return;
  const auto entries = mViewport->editHistory();
  const auto cursor = mViewport->editHistoryPosition();
  const bool mayJump = interactive && !mViewport->modelTransformActive();
  mUndoEditAction->setEnabled(mayJump && cursor > 0 && entries.at(cursor - 1).available);
  mRedoEditAction->setEnabled(mayJump && cursor < entries.size() && entries.at(cursor).available);
  mEditHistoryList->setEnabled(mayJump && !entries.isEmpty());
  if (mShownHistoryPosition == cursor && mEditHistoryList->currentRow() == cursor &&
      mShownHistoryLanguage == AppLanguage::current() && mShownHistory == entries) return;
  // Only refresh our own live confirmation; never replace a task message
  // or revive a notification that already expired.
  if (!mEditHistoryFeedback.isEmpty() && statusBar()->currentMessage() == mEditHistoryFeedback) {
    if (mShownHistory != entries || mEditHistoryList->currentRow() != cursor) {
      statusBar()->clearMessage();
    } else if (mShownHistoryLanguage != AppLanguage::current()) {
      showEditHistoryFeedback(mEditFeedbackOrigin, cursor);
    }
  }
  mShownHistory = entries;
  mShownHistoryPosition = cursor;
  mShownHistoryLanguage = AppLanguage::current();
  const auto describe = [&](QAction *action, bool undo, qsizetype index) {
    const bool exists = index >= 0 && index < entries.size();
    const bool available = exists && entries.at(index).available;
    if (!exists) {
      action->setText(undo ? QCoreApplication::translate("Workbench", "撤销编辑")
                           : QCoreApplication::translate("Workbench", "重做编辑"));
      action->setToolTip(undo ? QCoreApplication::translate("Workbench", "撤销上一次编辑 (Ctrl+Z)")
                              : QCoreApplication::translate("Workbench", "重做上一次编辑 (Ctrl+Y)"));
      action->setStatusTip({});
      return;
    }
    const auto description = editDescription(entries.at(index));
    const auto shortText = fontMetrics().elidedText(description, Qt::ElideMiddle,
                                                    AppTheme::scaled(330, mUiScalePercent));
    auto menuText = undo ? QCoreApplication::translate("Workbench", "撤销：%1").arg(shortText)
                         : QCoreApplication::translate("Workbench", "重做：%1").arg(shortText);
    action->setText(menuText.replace(QLatin1Char('&'), QStringLiteral("&&")));
    auto tip = undo ? QCoreApplication::translate("Workbench", "撤销：%1 (Ctrl+Z)").arg(description)
                    : QCoreApplication::translate("Workbench", "重做：%1 (Ctrl+Y)").arg(description);
    if (!available) tip += QLatin1Char('\n') +
        QCoreApplication::translate("Workbench", "操作涉及隐藏或暂不可用的模型。");
    action->setToolTip(tip);
    action->setStatusTip(tip);
  };
  describe(mUndoEditAction, true, cursor - 1);
  describe(mRedoEditAction, false, cursor);

  // A disabled entry is a barrier, not permission to bypass it with a jump.
  auto first = cursor, last = cursor;
  while (first > 0 && entries.at(first - 1).available) --first;
  while (last < entries.size() && entries.at(last).available) ++last;
  const QSignalBlocker blocker(mEditHistoryList);
  mEditHistoryPosition->setText(entries.isEmpty()
      ? QCoreApplication::translate("Workbench", "暂无编辑记录")
      : QCoreApplication::translate("Workbench", "当前步骤：%1 / %2").arg(cursor).arg(entries.size()));
  while (mEditHistoryList->count() > entries.size() + 1)
    delete mEditHistoryList->takeItem(mEditHistoryList->count() - 1);
  for (int row = 0; row <= entries.size(); ++row) {
    auto *item = mEditHistoryList->item(row);
    if (!item) item = new QListWidgetItem(mEditHistoryList);
    const auto label = row == 0 ? QCoreApplication::translate("Workbench", "最早可用状态")
                                : editDescription(entries.at(row - 1));
    const auto text = QString::number(row) + QStringLiteral("  ·  ") + label;
    const bool reachable = first <= row && row <= last;
    item->setText(text);
    item->setToolTip(reachable ? text : QCoreApplication::translate("Workbench", "操作涉及隐藏或暂不可用的模型。"));
    const auto icon = row == cursor ? WorkbenchIconId::Check :
                     row > cursor ? WorkbenchIconId::Redo :
                     row == 0 ? WorkbenchIconId::Home : editIcon(entries.at(row - 1).kind);
    item->setIcon(workbenchIcon(icon, palette()));
    item->setFlags(reachable ? Qt::ItemIsEnabled | Qt::ItemIsSelectable : Qt::NoItemFlags);
    auto font = mEditHistoryList->font();
    font.setBold(row == cursor);
    item->setFont(font);
  }
  if (mEditHistoryList->currentRow() != cursor) {
    mEditHistoryList->setCurrentRow(static_cast<int>(cursor));
    mEditHistoryList->scrollToItem(mEditHistoryList->currentItem());
  }
}

void MainWindow::createProjectDock() {
  mProjectDock = AppLanguage::text(new QDockWidget(QCoreApplication::translate("Workbench", "工程"), this), AppLanguage::source("工程"), "windowTitle");
  mProjectDock->setObjectName(QStringLiteral("projectDock"));
  mProjectDock->setMinimumSize(0, 0);
  mProjectDock->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
  installDockTitleBar(mProjectDock, mUiScalePercent);
  mProjectTree = new SceneTreeWidget(mProjectDock);
  static_cast<SceneTreeWidget *>(mProjectTree)->toggleSelectedVisibility = [this] {
    const QStringList ids = selectedSceneTreeIds();
    const auto objects = mWorkspace.sceneObjects();
    const bool anyVisible = std::any_of(objects.cbegin(), objects.cend(),
        [&](const auto &object) { return object.visible && ids.contains(object.id); });
    setSceneVisibility(ids, !anyVisible);
  };
  mProjectTree->setMinimumSize(0, 0);
  mProjectTree->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
  mProjectTree->setHeaderHidden(true);
  mProjectTree->setColumnCount(2);
  mProjectTree->header()->setStretchLastSection(false);
  mProjectTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
  mProjectTree->header()->setSectionResizeMode(1, QHeaderView::Fixed);
  mProjectTree->setColumnWidth(1, AppTheme::scaled(30, mUiScalePercent));
  mProjectTree->setItemDelegateForColumn(1, new SceneVisibilityDelegate(mProjectTree));
  mProjectTree->setSelectionBehavior(QAbstractItemView::SelectRows);
  mProjectTree->setAlternatingRowColors(false);
  mProjectTree->setUniformRowHeights(true);
  mProjectTree->setObjectName(QStringLiteral("projectTree"));
  mProjectTree->viewport()->setAcceptDrops(true);
  mProjectTree->viewport()->installEventFilter(this);
  mProjectTree->setSelectionMode(QAbstractItemView::ExtendedSelection);
  mProjectTree->setContextMenuPolicy(Qt::CustomContextMenu);
  mProjectDock->setWidget(mProjectTree);
  auto *projectList = new MultiItemList(mProjectTree, AppLanguage::source("卸载所选模型"),
      [this]() {
        for (const auto *item : mProjectTree->selectedItems())
          if (!item->data(0, Qt::UserRole + 2).toString().isEmpty()) { clearSceneImport(); return; }
      }, false);
  AppLanguage::bind(mProjectTree, "toolTip", AppLanguage::source("Ctrl 点选增减模型 · Shift 连选 · Ctrl+A 全选模型 · 点击眼睛或按空格显示或隐藏"));
  addDockWidget(Qt::LeftDockWidgetArea, mProjectDock);

  connect(mProjectTree, &QTreeWidget::itemSelectionChanged, this, [this]() {
    const QList<QTreeWidgetItem *> selection = mProjectTree->selectedItems();
    if (mProcessSupervisor.isRunning() || mSelectionBusy) { syncProjectTreeSelection(); return; }
    // With no document models, this is ordinary navigation among project
    // rows, not a model selection the viewport can apply or restore.
    if (mWorkspace.sceneObjects().isEmpty()) {
      updateSceneVisibilityActions();
      return;
    }
    QStringList ids;
    for (const auto *item : selection) {
      const QString id = item->data(0, Qt::UserRole + 2).toString();
      if (!id.isEmpty()) ids.append(id);
    }
    const auto *current = mProjectTree->currentItem();
    const QString active = current ? current->data(0, Qt::UserRole + 2).toString() : QString();
    QStringList visibleIds;
    for (const QString &id : ids)
      if (mViewport->sceneObjectVisible(id)) visibleIds.append(id);
    const QString requestedActive = ids.contains(active) ? active
        : (ids.contains(mWorkspace.activeSceneId()) || ids.isEmpty())
            ? mWorkspace.activeSceneId() : ids.constLast();
    QScopedValueRollback<bool> preserve(mPreserveProjectTree, true);
    const auto restoreSourceSelection = [this] {
      QScopedValueRollback<bool> restoreTree(mPreserveProjectTree, false);
      QScopedValueRollback<bool> restoreRows(mPreserveSceneTreeSelection, false);
      syncProjectTreeSelection();
      const QString activeId = mViewport->activeSceneId();
      if (!activeId.isEmpty() && mViewport->selectedSceneIds().isEmpty() &&
          !mViewport->sceneObjectVisible(activeId)) {
        const QSignalBlocker blocker(mProjectTree);
        for (QTreeWidgetItemIterator it(mProjectTree); *it; ++it)
          if ((*it)->data(0, Qt::UserRole + 2).toString() == activeId)
            (*it)->setSelected(true);
      }
      updateSceneVisibilityActions();
    };
    if (requestedActive != mWorkspace.activeSceneId() && !confirmDiscardSceneEdits()) {
      restoreSourceSelection(); return;
    }
    bool applied = false;
    {
      // Only hidden rows need a selection independent from transform IDs.
      // For an ordinary visible range, retain the pre-visibility Qt/viewport
      // synchronization rather than changing its selection/anchor lifecycle.
      QScopedValueRollback<bool> keepRows(mPreserveSceneTreeSelection,
          mPreserveSceneTreeSelection || ids.size() != visibleIds.size());
      // Full row IDs retain the inspected/exported source identity. The
      // viewport independently excludes hidden IDs from transform selection.
      applied = mViewport->setSceneSelection(ids, requestedActive);
    }
    if (!applied) { restoreSourceSelection(); return; }
    updateSceneVisibilityActions();
    statusBar()->showMessage(QCoreApplication::translate("Workbench", "已选中 %1 个模型（%2 个可见）；可用眼睛按钮或右键菜单切换显示。")
                                .arg(ids.size()).arg(visibleIds.size()), 6000);
  });
  connect(mProjectTree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *item, int column) {
    if (column != 1 || !item) return;
    const QString id = item->data(0, Qt::UserRole + 2).toString();
    if (!id.isEmpty()) setSceneVisibility({id}, item->checkState(1) == Qt::Checked);
  });
  connect(mProjectTree, &QTreeWidget::customContextMenuRequested, this,
          [this, projectList](const QPoint &position) {
            QTreeWidgetItem *item = mProjectTree->itemAt(position);
            if (item == nullptr) {
              return;
            }
            const QString kind =
                item->data(0, Qt::UserRole + 1).toString();
            if (!item->isSelected()) mProjectTree->setCurrentItem(item);
            else if (kind == QStringLiteral("scene") && !mProcessSupervisor.isRunning() && !mSelectionBusy) {
              const QString id = item->data(0, Qt::UserRole + 2).toString();
              QScopedValueRollback<bool> preserve(mPreserveProjectTree, true);
              if (!id.isEmpty() && id != mViewport->activeSceneId() && confirmDiscardSceneEdits()) {
                QScopedValueRollback<bool> preserveRows(mPreserveSceneTreeSelection, true);
                mViewport->setSceneSelection(selectedSceneTreeIds(), id);
              }
            }
            QMenu menu(mProjectTree);
            if (kind == QStringLiteral("dataset")) {
              menu.addAction(mClearDatasetAction);
            } else if (kind == QStringLiteral("reconstruction")) {
              menu.addAction(mClearReconstructionAction);
            } else if (kind == QStringLiteral("scene")) {
              menu.addAction(mFindModelAction);
              menu.addSeparator();
              updateSceneVisibilityActions();
              menu.addAction(mShowSelectedModelsAction);
              menu.addAction(mHideSelectedModelsAction);
              menu.addAction(mIsolateSelectedModelsAction);
              menu.addAction(mShowAllModelsAction);
              if(mE57IntensityAction->isEnabled())menu.addAction(mE57IntensityAction);
              if(mTextIntensityAction->isVisible())menu.addAction(mTextIntensityAction);
              menu.addSeparator();
              projectList->addToMenu(menu);
            } else if (kind == QStringLiteral("tasks")) {
              menu.addAction(mClearTasksAction);
            } else {
              return;
            }
            menu.exec(mProjectTree->viewport()->mapToGlobal(position));
          });
}

void MainWindow::createInspectorDock() {
  mInspectorDock = AppLanguage::text(new QDockWidget(QCoreApplication::translate("Workbench", "属性"), this), AppLanguage::source("属性"), "windowTitle");
  mInspectorDock->setObjectName(QStringLiteral("inspectorDock"));
  mInspectorDock->setMinimumSize(0, 0);
  mInspectorDock->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
  installDockTitleBar(mInspectorDock, mUiScalePercent);

  auto *scrollArea = new QScrollArea(mInspectorDock);
  scrollArea->setMinimumSize(0, 0);
  scrollArea->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
  scrollArea->setWidgetResizable(true);
  scrollArea->setFrameShape(QFrame::NoFrame);
  auto *panel = new InspectorPanel(scrollArea);
  panel->setObjectName(QStringLiteral("inspectorPanel"));
  auto *layout = new QVBoxLayout(panel);
  layout->setContentsMargins(12, 4, 12, 12);
  layout->setSpacing(8);

  layout->addWidget(createSectionTitle(AppLanguage::source("工程"), panel));
  auto *projectForm = new QFormLayout();
  projectForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
  projectForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  projectForm->setLabelAlignment(Qt::AlignLeft | Qt::AlignTop);
  projectForm->setHorizontalSpacing(12);
  projectForm->setVerticalSpacing(7);
  mProjectNameValue = createValueLabel(panel);
  mProjectNameValue->setObjectName(QStringLiteral("projectNameValue"));
  mProjectRootValue = createValueLabel(panel);
  mProjectRootValue->setObjectName(QStringLiteral("projectRootValue"));
  panel->addRow(projectForm, AppLanguage::source("名称"), mProjectNameValue);
  panel->addRow(projectForm, AppLanguage::source("路径"), mProjectRootValue);
  layout->addLayout(projectForm);

  layout->addWidget(createSectionTitle(AppLanguage::source("数据集"), panel));
  auto *datasetForm = new QFormLayout();
  datasetForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
  datasetForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  datasetForm->setLabelAlignment(Qt::AlignLeft | Qt::AlignTop);
  datasetForm->setHorizontalSpacing(12);
  datasetForm->setVerticalSpacing(7);
  mDatasetValue = createValueLabel(panel);
  mDatasetNameValue = createValueLabel(panel);
  mDatasetNameValue->setObjectName(QStringLiteral("datasetNameValue"));
  mDatasetNameValue->setTextFormat(Qt::PlainText);
  panel->addRow(datasetForm, AppLanguage::source("名称"), mDatasetNameValue);
  mImageCountValue = createValueLabel(panel);
  panel->addRow(datasetForm, AppLanguage::source("目录"), mDatasetValue);
  panel->addRow(datasetForm, AppLanguage::source("图像"), mImageCountValue);
  mCameraDatasetInfoValue = createValueLabel(panel);
  mCameraDatasetInfoValue->setObjectName(QStringLiteral("cameraDatasetInfoValue"));
  mCameraDatasetInfoValue->setTextFormat(Qt::PlainText);
  panel->addRow(datasetForm, AppLanguage::source("相机／尺度记录"), mCameraDatasetInfoValue);
  layout->addLayout(datasetForm);

  layout->addWidget(createSectionTitle(AppLanguage::source("场景"), panel));
  auto *sceneForm = new QFormLayout();
  sceneForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
  sceneForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  sceneForm->setLabelAlignment(Qt::AlignLeft | Qt::AlignTop);
  sceneForm->setHorizontalSpacing(12);
  sceneForm->setVerticalSpacing(7);
  mSceneValue = createValueLabel(panel);
  mSceneValue->setProperty("gswValueRole", QStringLiteral("sceneFile"));
  mGaussianCountValue = createValueLabel(panel);
  mPlyFormatValue = createValueLabel(panel);
  mCameraCountValue = createValueLabel(panel);
  mCoordinateSystemValue = createValueLabel(panel);
  mSceneCoordinateRelationValue = createValueLabel(panel);
  mSceneCoordinateRelationValue->setObjectName(QStringLiteral("sceneCoordinateRelationValue"));
  mSceneCoordinateRelationValue->setTextFormat(Qt::PlainText);
  mSceneUnitValue = createValueLabel(panel);
  mSceneCenterValue = createValueLabel(panel);
  mSceneSizeValue = createValueLabel(panel);
  mSceneBoundsValue = createValueLabel(panel);
  mDisplayShiftValue = createValueLabel(panel);
  mReferencePlaneValue = createValueLabel(panel);
  mSceneTransformValue = createValueLabel(panel);
  panel->addRow(sceneForm, AppLanguage::source("文件"), mSceneValue);
  panel->addRow(sceneForm, AppLanguage::source("数量"), mGaussianCountValue);
  panel->addRow(sceneForm, AppLanguage::source("格式"), mPlyFormatValue);
  panel->addRow(sceneForm, AppLanguage::source("相机"), mCameraCountValue);
  panel->addRow(sceneForm, AppLanguage::source("坐标系"), mCoordinateSystemValue);
  panel->addRow(sceneForm, AppLanguage::source("场景坐标关系"), mSceneCoordinateRelationValue);
  panel->addRow(sceneForm, AppLanguage::source("单位"), mSceneUnitValue);
  panel->addRow(sceneForm, AppLanguage::source("中心"), mSceneCenterValue);
  panel->addRow(sceneForm, AppLanguage::source("尺寸"), mSceneSizeValue);
  panel->addRow(sceneForm, AppLanguage::source("范围"), mSceneBoundsValue);
  panel->addRow(sceneForm, AppLanguage::source("显示变换"), mDisplayShiftValue);
  panel->addRow(sceneForm, AppLanguage::source("模型变换"), mSceneTransformValue);
  panel->addRow(sceneForm, AppLanguage::source("基准面"), mReferencePlaneValue);
  layout->addLayout(sceneForm);
  layout->addStretch(1);

  scrollArea->setWidget(panel);
  mInspectorDock->setWidget(scrollArea);
  addDockWidget(Qt::RightDockWidgetArea, mInspectorDock);
}

void MainWindow::createTaskDock() {
  mTaskDock = AppLanguage::text(new QDockWidget(QCoreApplication::translate("Workbench", "任务与日志"), this), AppLanguage::source("任务与日志"), "windowTitle");
  mTaskDock->setObjectName(QStringLiteral("taskDock"));
  mTaskDock->setMinimumSize(0, 0);
  mTaskDock->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
  installDockTitleBar(mTaskDock, mUiScalePercent);

  mTaskTabs = new QTabWidget(mTaskDock);
  mTaskTabs->setMinimumSize(0, 0);
  mTaskTabs->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
  mTaskTable = new QTableWidget(0, 4, mTaskTabs);
  mTaskTable->setObjectName(QStringLiteral("taskRecords"));
  auto *taskList = new MultiItemList(mTaskTable, AppLanguage::source("移除所选任务记录"),
      [this]() { removeSelectedTaskRecords(); }, false);
  mTaskTable->setHorizontalHeaderLabels(
      {QCoreApplication::translate("Workbench", "状态"), QCoreApplication::translate("Workbench", "任务"),
       QCoreApplication::translate("Workbench", "开始时间"), QCoreApplication::translate("Workbench", "结果")});
  mTaskTable->setSelectionBehavior(QAbstractItemView::SelectRows);
  mTaskTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
  mTaskTable->verticalHeader()->setVisible(false);
  mTaskTable->horizontalHeader()->setSectionResizeMode(
      0, QHeaderView::ResizeToContents);
  mTaskTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
  mTaskTable->horizontalHeader()->setSectionResizeMode(
      2, QHeaderView::ResizeToContents);
  mTaskTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);

  mTaskDetailsAction = AppLanguage::text(new QAction(this), AppLanguage::source("任务详情"));
  mTaskDetailsAction->setObjectName(QStringLiteral("taskDetailsAction"));
  mOpenTaskFolderAction = AppLanguage::text(new QAction(this), AppLanguage::source("打开任务文件夹"));
  mOpenTaskFolderAction->setObjectName(QStringLiteral("openTaskFolderAction"));
  mCopyTaskSummaryAction = AppLanguage::text(new QAction(this), AppLanguage::source("复制任务摘要"));
  mCopyTaskSummaryAction->setObjectName(QStringLiteral("copyTaskSummaryAction"));
  connect(mTaskDetailsAction, &QAction::triggered, this, &MainWindow::showSelectedTaskDetails);
  connect(mOpenTaskFolderAction, &QAction::triggered, this, &MainWindow::openSelectedTaskFolder);
  connect(mCopyTaskSummaryAction, &QAction::triggered, this, &MainWindow::copySelectedTaskSummaries);
  connect(mTaskTable->selectionModel(), &QItemSelectionModel::selectionChanged,
          this, &MainWindow::updateTaskRecordActions);
  connect(mTaskTable, &QTableWidget::cellDoubleClicked, this, [this](int, int) { showSelectedTaskDetails(); });
  mTaskTable->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(mTaskTable, &QWidget::customContextMenuRequested, this, [this, taskList](const QPoint &position) {
    const auto index = mTaskTable->indexAt(position);
    if (index.isValid() && !mTaskTable->selectionModel()->isSelected(index))
      mTaskTable->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    updateTaskRecordActions();
    QMenu menu(mTaskTable);
    menu.addActions({mTaskDetailsAction, mOpenTaskFolderAction, mCopyTaskSummaryAction});
    menu.addSeparator();
    taskList->addToMenu(menu);
    menu.exec(mTaskTable->viewport()->mapToGlobal(position));
  });
  mTaskPage = new QWidget(mTaskTabs);
  auto *taskLayout = new QVBoxLayout(mTaskPage);
  taskLayout->setContentsMargins(0, 0, 0, 0);
  taskLayout->setSpacing(2);
  auto *taskBar = new QToolBar(mTaskPage);
  taskBar->setObjectName(QStringLiteral("taskRecordToolbar"));
  taskBar->setMovable(false);
  taskBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  taskBar->addActions({mTaskDetailsAction, mOpenTaskFolderAction, mCopyTaskSummaryAction});
  AppLanguage::bind(taskBar, "toolTip", AppLanguage::source("任务日志仅在本次会话保留；每项任务最多保留最近 512 Ki 字符。"));
  taskLayout->addWidget(taskBar);
  taskLayout->addWidget(mTaskTable, 1);

  mTrainingMonitor = new TrainingMonitorWidget(mTaskTabs);

  mConsole = new QPlainTextEdit(mTaskTabs);
  mConsole->setObjectName(QStringLiteral("taskConsole"));
  mConsole->setReadOnly(true);
  mConsole->setMaximumBlockCount(10000);
  mConsole->setLineWrapMode(QPlainTextEdit::NoWrap);

  mLogPage = new QWidget(mTaskTabs);
  auto *logLayout = new QVBoxLayout(mLogPage);
  logLayout->setContentsMargins(0, 0, 0, 0);
  logLayout->setSpacing(2);
  auto *logBar = new QToolBar(mLogPage);
  logBar->setObjectName(QStringLiteral("logToolbar"));
  logBar->setMovable(false);
  logBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  mFollowLogsAction = AppLanguage::text(new QAction(this), AppLanguage::source("跟随最新日志"));
  mFollowLogsAction->setObjectName(QStringLiteral("followLatestLogsAction"));
  mFollowLogsAction->setCheckable(true);
  mFollowLogsAction->setChecked(QSettings().value(QStringLiteral("ui/followLogs"), true).toBool());
  connect(mFollowLogsAction, &QAction::toggled, this, [this](bool follow) {
    QSettings().setValue(QStringLiteral("ui/followLogs"), follow);
    if (follow) mConsole->verticalScrollBar()->setValue(mConsole->verticalScrollBar()->maximum());
  });
  mExportLogsAction = AppLanguage::text(new QAction(this), AppLanguage::source("导出当前日志..."));
  mExportLogsAction->setObjectName(QStringLiteral("exportCurrentLogsAction"));
  connect(mExportLogsAction, &QAction::triggered, this, &MainWindow::exportCurrentLogs);
  logBar->addActions({mFollowLogsAction, mExportLogsAction});
  AppLanguage::bind(logBar, "toolTip", AppLanguage::source("当前日志最多保留 10000 行；导出的是当前保留内容。"));
  logLayout->addWidget(logBar);
  logLayout->addWidget(mConsole, 1);

  mTaskTabs->addTab(mTaskPage, QCoreApplication::translate("Workbench", "任务"));
  mTaskTabs->addTab(mTrainingMonitor, QCoreApplication::translate("Workbench", "训练监视"));
  mTaskTabs->addTab(mLogPage, QCoreApplication::translate("Workbench", "日志"));
  AppLanguage::onChanged(mTaskTabs, [this]() {
    mTaskTabs->setTabText(mTaskTabs->indexOf(mTaskPage), QCoreApplication::translate("Workbench", "任务"));
    mTaskTabs->setTabText(mTaskTabs->indexOf(mTrainingMonitor), QCoreApplication::translate("Workbench", "训练监视"));
    mTaskTabs->setTabText(mTaskTabs->indexOf(mLogPage), QCoreApplication::translate("Workbench", "日志"));
    mTaskTable->setHorizontalHeaderLabels({QCoreApplication::translate("Workbench", "状态"),
        QCoreApplication::translate("Workbench", "任务"), QCoreApplication::translate("Workbench", "开始时间"),
        QCoreApplication::translate("Workbench", "结果")});
  });
  mTaskDock->setWidget(mTaskTabs);
  addDockWidget(Qt::BottomDockWidgetArea, mTaskDock);
  connect(mTaskTabs, &QTabWidget::currentChanged, this, &MainWindow::scheduleDockAdaptation);
  connect(mTaskTable->model(), &QAbstractItemModel::rowsInserted, this, &MainWindow::scheduleDockAdaptation);
  connect(mTaskTable->model(), &QAbstractItemModel::rowsRemoved, this, &MainWindow::scheduleDockAdaptation);
  connect(&mWorkspace, &WorkspaceDocument::changed, this, &MainWindow::scheduleDockAdaptation);
  updateTaskRecordActions();
}

void MainWindow::createStatusBar() {
  mProjectStatus = AppLanguage::text(new QLabel(QCoreApplication::translate("Workbench", "未打开工程"), this), AppLanguage::source("未打开工程"));
  mProjectStatus->setObjectName(QStringLiteral("mutedLabel"));
  // Mirror the viewport's current presentation, not a separately timed FPS.
  mRendererStatus = new QLabel(this);
  mRendererStatus->setTextFormat(Qt::PlainText);
  mRendererStatus->setObjectName(QStringLiteral("statusWarn"));
  mRendererStatus->setProperty("gswStatusRole", QStringLiteral("renderer"));
  mEditStatus = AppLanguage::text(new QLabel(QCoreApplication::translate("Workbench", "选择 0 | 删除 0"), this), AppLanguage::source("选择 0 | 删除 0"));
  mEditStatus->setObjectName(QStringLiteral("mutedLabel"));
  mScaleStatus = new QLabel(this);
  mScaleStatus->setObjectName(QStringLiteral("uiScaleStatus"));
  statusBar()->addWidget(mProjectStatus, 1);
  statusBar()->addPermanentWidget(mRendererStatus);
  statusBar()->addPermanentWidget(mEditStatus);
  statusBar()->addPermanentWidget(mScaleStatus);
  refreshRendererStatus();
}

void MainWindow::refreshRendererStatus() {
  if (!mRendererStatus || !mViewport) return;
  QString text;
  const bool gpuPreview = mViewport->trainingGpuPreviewActive();
  const bool gpuNotice = gpuPreview || mRendererShowGpuNotice;
  const bool hasScene = !mViewport->scenePath().isEmpty() || mViewport->visibleModelAvailable();
  const QString frameRate = mViewport->viewportPerformanceText();
  if (gpuNotice && !gpuPreview) {
    const QString previewMode = mRendererStatus->property("gpuPreviewMode").toString();
    const QString detail = mRendererStatus->property("gpuPreviewDetail").toString();
    text = detail.isEmpty() ? previewMode : QStringLiteral("%1 | %2").arg(previewMode, detail);
    if (!frameRate.isEmpty()) text += QStringLiteral(" · ") + frameRate;
  } else if (mRendererStatusPhase == RendererStatusPhase::Loading) {
    text = QCoreApplication::translate("Workbench", "正在读取 PLY 场景");
  } else if (mRendererStatusPhase == RendererStatusPhase::Failed) {
    text = QCoreApplication::translate("Workbench", "PLY 场景读取失败");
  } else {
    text = mViewport->viewportStatusText();
  }
  if (mRendererStatus->text() != text) mRendererStatus->setText(text);
  mRendererStatus->setToolTip(mViewport->viewportDetailsText());
  const QString role = (gpuNotice ? gpuPreview : hasScene && mRendererStatusPhase == RendererStatusPhase::Normal)
      ? QStringLiteral("statusOk") : QStringLiteral("statusWarn");
  if (mRendererStatus->objectName() != role) {
    mRendererStatus->setObjectName(role);
    mRendererStatus->style()->unpolish(mRendererStatus);
    mRendererStatus->style()->polish(mRendererStatus);
  }
}

void MainWindow::showViewportDetails() {
  if (mViewportDetailsDialog) {
    mViewportDetailsDialog->show();
    return;
  }
  auto *dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("viewportDetailsDialog"));
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  AppLanguage::bind(dialog, "windowTitle", AppLanguage::source("视口详情"));
  dialog->resize(AppTheme::scaled(620, mUiScalePercent),
                 AppTheme::scaled(360, mUiScalePercent));
  mViewportDetailsDialog = dialog;
  // WA_DeleteOnClose schedules DeferredDelete. A finished dialog must stop
  // being the reopen target immediately, not only when QPointer later clears.
  connect(dialog, &QDialog::finished, this, [this, dialog] {
    if (mViewportDetailsDialog == dialog) mViewportDetailsDialog.clear();
  });
  auto *layout = new QVBoxLayout(dialog);
  auto *details = new QPlainTextEdit(dialog);
  details->setObjectName(QStringLiteral("viewportDetailsText"));
  details->setReadOnly(true);
  AppLanguage::bind(details, "accessibleName", AppLanguage::source("视口详情"));
  details->setLineWrapMode(QPlainTextEdit::WidgetWidth);
  layout->addWidget(details, 1);
  auto *buttons = new QDialogButtonBox(dialog);
  auto *copy = AppLanguage::text(
      buttons->addButton(QString(), QDialogButtonBox::ActionRole),
      AppLanguage::source("复制详情"));
  copy->setObjectName(QStringLiteral("copyViewportDetailsButton"));
  auto *grid = AppLanguage::text(
      buttons->addButton(QString(), QDialogButtonBox::ActionRole),
      AppLanguage::source("网格设置"));
  grid->setObjectName(QStringLiteral("viewportDetailsGridSettingsButton"));
  auto *close = AppLanguage::text(
      buttons->addButton(QString(), QDialogButtonBox::RejectRole),
      AppLanguage::source("关闭"));
  close->setObjectName(QStringLiteral("closeViewportDetailsButton"));
  layout->addWidget(buttons);
  const auto refresh = [this, details]() {
    const QString current = mViewport->viewportDetailsText();
    if (details->toPlainText() == current) return;
    const QTextCursor previous = details->textCursor();
    const int scroll = details->verticalScrollBar()->value();
    const int horizontalScroll = details->horizontalScrollBar()->value();
    details->setPlainText(current);
    QTextCursor cursor = details->textCursor();
    const int end = static_cast<int>(current.size());
    cursor.setPosition(std::min(previous.anchor(), end));
    cursor.setPosition(std::min(previous.position(), end), QTextCursor::KeepAnchor);
    details->setTextCursor(cursor);
    details->verticalScrollBar()->setValue(scroll);
    details->horizontalScrollBar()->setValue(horizontalScroll);
  };
  connect(mViewport, &NativeViewport::viewportPresentationChanged,
          dialog, refresh);
  AppLanguage::onChanged(dialog, refresh);
  connect(copy, &QPushButton::clicked, dialog, [this]() {
    QApplication::clipboard()->setText(mViewport->viewportDetailsText());
  });
  connect(grid, &QPushButton::clicked, this,
          &MainWindow::showViewportGridSettings);
  connect(close, &QPushButton::clicked, dialog, &QDialog::reject);
  refresh();
  dialog->show();
}

void MainWindow::showViewportGridSettings() {
  const ViewportGridSettings previous = mViewport->viewportGridSettings();
  ViewportGridDialog dialog(previous, mViewport->sceneReferenceCoordinates(), this);
  if (dialog.exec() != QDialog::Accepted) return;
  const ViewportGridSettings selected = dialog.settings();
  const auto json = selected.toJson();
  QString error;
  if (!json) {
    showError(QCoreApplication::translate("Workbench", "网格设置"),
              QCoreApplication::translate("Workbench", "视口网格设置无效。"));
    return;
  }
  if (!mViewport->validateViewportGridSettingsForDisplay(selected, &error) ||
      !mViewport->setViewportGridSettings(selected, &error)) {
    showError(QCoreApplication::translate("Workbench", "网格设置"), error);
    return;
  }
  if (mWorkspace.hasProject() &&
      !mWorkspace.setViewportGridSettings(*json, &error)) {
    // The document is authoritative for persistence. A failed write must not
    // leave the viewport displaying an unrecorded, partly applied setting.
    QString rollbackError;
    const bool restored = mViewport->setViewportGridSettings(previous, &rollbackError);
    showError(QCoreApplication::translate("Workbench", "网格设置"), error);
    if (!restored) appendTaskEvent(AppLanguage::diagnosticText(rollbackError));
  }
}

void MainWindow::applyWorkspaceGridSettings() {
  const auto settings =
      ViewportGridSettings::fromJson(mWorkspace.viewportGridSettings());
  QString error;
  if (!settings) {
    appendTaskEvent(QCoreApplication::translate("Workbench", "视口网格设置无效。"));
    return;
  }
  if (!mViewport->setViewportGridSettings(*settings, &error))
    appendTaskEvent(AppLanguage::diagnosticText(error));
}

void MainWindow::restoreWindowState() {
  QSettings settings;
  const QByteArray geometry =
      settings.value(QStringLiteral("window/geometry")).toByteArray();
  const QByteArray state =
      settings.value(QStringLiteral("window/state")).toByteArray();
  updateEffectiveWindowMinimum();
  if (!geometry.isEmpty()) {
    restoreGeometry(geometry);
  } else {
    const QRect available =
        QGuiApplication::primaryScreen()->availableGeometry();
    const QSize size(std::min(available.width() * 92 / 100, 1600),
                     std::min(available.height() * 90 / 100, 1000));
    const QSize capacity = AppTheme::effectiveWindowMinimum(available.size(), available.size(), mainWindowFrameMargins(*this));
    resize(AppTheme::fitWindowResolution(size, capacity, minimumSize()));
    centerWindowFrame(*this, available);
  }
  if (state.isEmpty() || !restoreState(state, kDockLayoutStateVersion)) {
    resetDockLayout();
  } else {
    // Qt applies the saved splitter extents when the window is first laid out.
    // Only migrate an intact legacy default, not an arbitrary short task pane.
    const auto key = QStringLiteral("window/adaptiveDocks");
    const auto names = settings.value(key).toStringList();
    QTimer::singleShot(0, this, [this, names, firstUpgrade = !settings.contains(key)] {
      bool legacy = false;
      if (firstUpgrade && dockWidgetArea(mProjectDock) == Qt::LeftDockWidgetArea &&
          dockWidgetArea(mInspectorDock) == Qt::RightDockWidgetArea &&
          dockWidgetArea(mTaskDock) == Qt::BottomDockWidgetArea &&
          mProjectDock->isVisible() && mInspectorDock->isVisible() && mTaskDock->isVisible() &&
          !mProjectDock->isFloating() && !mInspectorDock->isFloating() && !mTaskDock->isFloating()) {
        for (const int scale : {90, 100, 110, 125, 150}) {
          if (qAbs(mProjectDock->width() - AppTheme::scaled(225, scale)) <= 1 &&
              qAbs(mInspectorDock->width() - AppTheme::scaled(270, scale)) <= 1 &&
              qAbs(mTaskDock->height() - AppTheme::scaled(105, scale)) <= 1) {
            legacy = true;
            break;
          }
        }
      }
      for (auto *dock : {mProjectDock, mInspectorDock, mTaskDock}) {
        if (legacy || names.contains(dock->objectName())) mAdaptiveDockExtents.insert(dock, 0);
      }
      adaptDefaultDocks();
    });
  }
  fitOversizedWindowToScreen();
}

void MainWindow::updateEffectiveWindowMinimum() {
  if (property("gswUiPerformancePrepared").toBool()) return;
  QScreen *active = screen() ? screen() : QGuiApplication::primaryScreen();
  setMinimumSize(active ? AppTheme::effectiveWindowMinimum(QSize(940, 620),
      active->availableGeometry().size(), mainWindowFrameMargins(*this)) : QSize(940, 620));
}

void MainWindow::fitOversizedWindowToScreen() {
  if (property("gswUiPerformancePrepared").toBool() || isMinimized()) return;
  QScreen *active = screen() ? screen() : QGuiApplication::primaryScreen();
  if (!active) return;
  updateEffectiveWindowMinimum();
  if (isMaximized() || isFullScreen()) return;
  const QRect available = active->availableGeometry();
  const QSize capacity = AppTheme::effectiveWindowMinimum(available.size(), available.size(), mainWindowFrameMargins(*this));
  // Do not snap an intentionally spanning/dragged window just for moving
  // between screens. Resize only when its client cannot fit the active screen.
  if (width() <= capacity.width() && height() <= capacity.height()) return;
  resize(AppTheme::fitWindowResolution(size(), capacity, minimumSize()));
  centerWindowFrame(*this, available);
}

void MainWindow::saveWindowState() {
  QSettings settings;
  settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
  settings.setValue(QStringLiteral("window/state"),
                    saveState(kDockLayoutStateVersion));
  QStringList managed;
  for (auto *dock : {mProjectDock, mInspectorDock, mTaskDock}) {
    const int extent = dock == mTaskDock ? dock->height() : dock->width();
    if (!dock->isFloating() && !dock->isHidden() &&
        mAdaptiveDockExtents.value(dock, -1) == extent)
      managed.append(dock->objectName());
    const QSize floatingSize = dock->property("gswFloatingSize").toSize();
    if (floatingSize.isValid())
      settings.setValue(QStringLiteral("window/floatingSize/") + dock->objectName(), floatingSize);
  }
  settings.setValue(QStringLiteral("window/adaptiveDocks"), managed);
}

void MainWindow::resetDockLayout() {
  mEditHistoryDock->hide();
  mEditHistoryDock->setFloating(false);
  addDockWidget(Qt::LeftDockWidgetArea, mEditHistoryDock);
  for (auto *dock : {mProjectDock, mInspectorDock, mTaskDock}) {
    if (dock->isFullScreen()) WindowUi::toggleFullScreen(dock);
    if (dock->isMaximized()) dock->showNormal();
    dock->setFloating(false);
  }
  addDockWidget(Qt::LeftDockWidgetArea, mProjectDock);
  addDockWidget(Qt::RightDockWidgetArea, mInspectorDock);
  addDockWidget(Qt::BottomDockWidgetArea, mTaskDock);
  mProjectDock->show();
  mInspectorDock->show();
  mTaskDock->show();
  updateDockMetrics();
  for (auto *dock : {mProjectDock, mInspectorDock, mTaskDock})
    mAdaptiveDockExtents.insert(dock, 0);
  adaptDefaultDocks();
}

void MainWindow::scheduleDockAdaptation() {
  if (mDockAdaptationPending || mAdaptiveDockExtents.isEmpty()) return;
  mDockAdaptationPending = true;
  QTimer::singleShot(0, this, [this] {
    mDockAdaptationPending = false;
    adaptDefaultDocks();
  });
}

void MainWindow::adaptDefaultDocks(const int previousScalePercent) {
  if (!mTaskDock || isMinimized()) return;
  const bool rescale = previousScalePercent > 0 && previousScalePercent != mUiScalePercent;
  const auto target = [this, rescale, previousScalePercent](
      QDockWidget *dock, Qt::DockWidgetArea area, int desired) {
    if (dock->isFloating() || dock->isHidden() || dockWidgetArea(dock) != area ||
        !tabifiedDockWidgets(dock).isEmpty()) return 0;
    const int actual = dock == mTaskDock ? dock->height() : dock->width();
    const int last = mAdaptiveDockExtents.value(dock, -1);
    if (last > 0 && isVisible() && actual != last) {
      // A splitter was moved. Leave this dock alone on later resizes and
      // content changes, but retain the existing relative UI scale behavior.
      mAdaptiveDockExtents.remove(dock);
    }
    if (!mAdaptiveDockExtents.contains(dock))
      return rescale ? AppTheme::rescaledDockExtent(actual, previousScalePercent,
                                                   mUiScalePercent, 1) : 0;
    if (last == desired) return 0;
    mAdaptiveDockExtents.insert(dock, desired);
    return desired;
  };
  // Reserve at least 40% of the client width (less separators) for the scene.
  // Use small width steps so a continuous drag doesn't constantly move splitters.
  const auto side = [this](int preferred, int percent) {
    return qMin(AppTheme::scaled(preferred, mUiScalePercent),
                qMax(1, (width() * percent / 800) * 8));
  };
  const int project = target(mProjectDock, Qt::LeftDockWidgetArea, side(246, 29));
  const int inspector = target(mInspectorDock, Qt::RightDockWidgetArea, side(320, 31));
  const bool compact = mTaskTabs->currentWidget() == mTaskPage &&
      mTaskTable->rowCount() == 0 && mWorkspace.scenePath().isEmpty() &&
      mWorkspace.datasetPath().isEmpty();
  const int tray = target(mTaskDock, Qt::BottomDockWidgetArea,
      qMin(AppTheme::scaled(compact ? 138 : 192, mUiScalePercent), qMax(1, height() * 38 / 100)));
  if (project && inspector)
    resizeDocks({mProjectDock, mInspectorDock}, {project, inspector}, Qt::Horizontal);
  else if (project)
    resizeDocks({mProjectDock}, {project}, Qt::Horizontal);
  else if (inspector)
    resizeDocks({mInspectorDock}, {inspector}, Qt::Horizontal);
  if (tray) resizeDocks({mTaskDock}, {tray}, Qt::Vertical);
  if (isVisible() && (project || inspector || tray)) layout()->activate();
}

void MainWindow::updateDockMetrics() {
  updateDockTitleBarScale(mProjectDock, mUiScalePercent);
  updateDockTitleBarScale(mInspectorDock, mUiScalePercent);
  updateDockTitleBarScale(mTaskDock, mUiScalePercent);
  updateDockTitleBarScale(mEditHistoryDock, mUiScalePercent);
  if (mEditHistoryDock) {
    mEditHistoryDock->widget()->setMinimumHeight(mEditHistoryList->fontMetrics().lineSpacing());
  }
  if (mProjectDock != nullptr) {
    mProjectDock->setMinimumWidth(0);
  }
  if (mProjectTree != nullptr) {
    mProjectTree->setIndentation(AppTheme::scaled(11, mUiScalePercent));
    mProjectTree->header()->setMinimumSectionSize(AppTheme::scaled(24, mUiScalePercent));
    mProjectTree->setColumnWidth(1, AppTheme::scaled(26, mUiScalePercent));
  }
  if (mInspectorDock != nullptr) {
    mInspectorDock->setMinimumWidth(0);
  }
  if (mTaskDock != nullptr) {
    mTaskDock->setMinimumHeight(0);
    // Avoid inheriting a tall style-specific header when there is only
    // enough space for the controls, the header and a single task row.
    auto *header = mTaskTable->horizontalHeader();
    header->setFixedHeight(header->fontMetrics().height() + AppTheme::scaled(14, mUiScalePercent));
    mTaskTable->verticalHeader()->setDefaultSectionSize(
        qMax(AppTheme::scaled(25, mUiScalePercent),
             mTaskTable->fontMetrics().height() + AppTheme::scaled(6, mUiScalePercent)));
  }
}

void MainWindow::refreshAutomaticTheme() {
  const QTime localTime = QTime::currentTime();
  if (AppTheme::refreshAutomaticTheme(*qApp, localTime)) refreshThemePresentation();
  if (AppTheme::currentThemeMode() == UiThemeMode::Automatic)
    mAutomaticThemeTimer->start(AppTheme::automaticThemeCheckInterval(localTime));
  else
    mAutomaticThemeTimer->stop();
}

void MainWindow::refreshThemePresentation() {
  // Rebuild theme-dependent icons only; never rebuild the project tree,
  // reconnect a worker or reload a scene when changing appearance.
  if (mCameraPhotoLocation)
    mCameraPhotoLocation->setIcon(workbenchIcon(WorkbenchIconId::OpenProject, palette()));
  const std::pair<QAction *, WorkbenchIconId> icons[] = {
      {mNewProjectAction, WorkbenchIconId::NewProject},
      {mOpenProjectAction, WorkbenchIconId::OpenProject},
      {mSaveAction, WorkbenchIconId::Save},
      {mSaveAsAction, WorkbenchIconId::SaveAs},
      {mRecoveryCenterAction, WorkbenchIconId::Restore},
      {mSnapshotHistoryAction, WorkbenchIconId::Logs},
      {mConfigureBackupAction, WorkbenchIconId::Settings},
      {mExternalBackupsAction, WorkbenchIconId::Folder},
      {mImportDatasetAction, WorkbenchIconId::ImportMedia},
      {mImportDatasetDirectoryAction, WorkbenchIconId::Folder},
      {mImportCameraDatasetAction, WorkbenchIconId::Camera},
      {mAttachDatasetAction, WorkbenchIconId::Dataset},
      {mImportSceneAction, WorkbenchIconId::ImportModel},
      {mClearDatasetAction, WorkbenchIconId::Delete},
      {mClearReconstructionAction, WorkbenchIconId::Delete},
      {mClearSceneAction, WorkbenchIconId::Remove},
      {mClearTasksAction, WorkbenchIconId::ClearSelection},
      {findChild<QAction *>(QStringLiteral("environmentAction")), WorkbenchIconId::Settings},
      {mReconstructAction, WorkbenchIconId::Reconstruct},
      {mTrainAction, WorkbenchIconId::Train},
      {mGenerateMeshAction, WorkbenchIconId::GenerateMesh},
      {mPauseTrainingAction, WorkbenchIconId::Pause},
      {mResumeTrainingAction, WorkbenchIconId::Resume},
      {mGenerationHistoryAction, WorkbenchIconId::Logs},
      {mStopAction, WorkbenchIconId::Stop},
      {findChild<QAction *>(QStringLiteral("resetCameraAction")), WorkbenchIconId::FitView},
      {findChild<QAction *>(QStringLiteral("resetLayoutAction")), WorkbenchIconId::Restore},
      {findChild<QAction *>(QStringLiteral("exitAction")), WorkbenchIconId::Close},
      {findChild<QAction *>(QStringLiteral("resourceBudgetAction")), WorkbenchIconId::Settings},
      {findChild<QAction *>(QStringLiteral("fitWindowToScreenAction")), WorkbenchIconId::FitView},
      {mGaussianRenderAction, WorkbenchIconId::Gaussians},
      {mMeshRenderAction, WorkbenchIconId::Mesh},
      {mPointRenderAction, WorkbenchIconId::Points},
      {mShowCamerasAction, WorkbenchIconId::Camera},
      {mTaskPreviewAction, WorkbenchIconId::Inspect},
      {mPausePreviewAction, WorkbenchIconId::Pause},
      {mInspectAction, WorkbenchIconId::Inspect},
      {mLockEditToolsAction, mLockEditToolsAction->isChecked()
          ? WorkbenchIconId::Locked : WorkbenchIconId::Unlocked},
      {mObservationTrackballAction, WorkbenchIconId::Orbit},
      {mFindModelAction, WorkbenchIconId::FitView},
      {mShowSelectedModelsAction, WorkbenchIconId::VisibleOnly},
      {mHideSelectedModelsAction, WorkbenchIconId::VisibleOnly},
      {mIsolateSelectedModelsAction, WorkbenchIconId::Scene},
      {mShowAllModelsAction, WorkbenchIconId::VisibleOnly},
      {mMoveModelAction, WorkbenchIconId::Move},
      {mRotateModelAction, WorkbenchIconId::Rotate},
      {mScaleModelAction, WorkbenchIconId::Scale},
      {mRectangleAction, WorkbenchIconId::BoxSelect},
      {mLassoAction, WorkbenchIconId::Lasso},
      {mBrushAction, WorkbenchIconId::Brush},
      {mVisibleOnlyAction, WorkbenchIconId::VisibleOnly},
      {mClearSelectionAction, WorkbenchIconId::ClearSelection},
      {mInvertSelectionAction, WorkbenchIconId::InvertSelection},
      {mDeleteSelectionAction, WorkbenchIconId::Delete},
      {mUndoEditAction, WorkbenchIconId::Undo},
      {mRedoEditAction, WorkbenchIconId::Redo},
      {mExportModelAction, WorkbenchIconId::ExportModel},
      {mExportCropAction, WorkbenchIconId::Crop},
      {mExportCoordinateReportAction, WorkbenchIconId::Details},
      {mReloadModelMetadataAction, WorkbenchIconId::Details},
      {mModelBasePlaneAction, WorkbenchIconId::Scene},
      {mWorldZeroPlaneAction, WorkbenchIconId::Global},
      {mTaskDetailsAction, WorkbenchIconId::Details},
      {mOpenTaskFolderAction, WorkbenchIconId::Folder},
      {mCopyTaskSummaryAction, WorkbenchIconId::Copy},
      {mFollowLogsAction, WorkbenchIconId::Logs},
      {mExportLogsAction, WorkbenchIconId::ExportModel},
      {mProjectDock->toggleViewAction(), WorkbenchIconId::Folder},
      {mInspectorDock->toggleViewAction(), WorkbenchIconId::Details},
      {mTaskDock->toggleViewAction(), WorkbenchIconId::Tasks},
      {mEditHistoryDock->toggleViewAction(), WorkbenchIconId::Logs}};
  for (const auto &[action, icon] : icons)
    if (action) action->setProperty("gswWorkbenchIconId", static_cast<int>(icon));
  // Menu and dialog actions with a semantic mapping are refreshed in place.
  // Their checked state, selection and user data remain untouched.
  for (QAction *action : findChildren<QAction *>()) {
    const QVariant id = action->property("gswWorkbenchIconId");
    if (id.isValid())
      action->setIcon(workbenchIcon(static_cast<WorkbenchIconId>(id.toInt()), palette()));
  }
  for (QTreeWidgetItemIterator it(mProjectTree); *it; ++it) {
    const QVariant id = (*it)->data(0, kWorkbenchTreeIconRole);
    if (id.isValid())
      (*it)->setIcon(0, workbenchIcon(static_cast<WorkbenchIconId>(id.toInt()), mProjectTree->palette()));
  }
  for (auto *bar : findChildren<QToolBar *>()) {
    if (auto *more = bar->findChild<QToolButton *>(QStringLiteral("qt_toolbar_ext_button")))
      more->setIcon(workbenchIcon(WorkbenchIconId::Forward, palette()));
  }
  mTaskTabs->setTabIcon(mTaskTabs->indexOf(mTaskPage), workbenchIcon(WorkbenchIconId::Tasks, palette()));
  mTaskTabs->setTabIcon(mTaskTabs->indexOf(mTrainingMonitor), workbenchIcon(WorkbenchIconId::Train, palette()));
  mTaskTabs->setTabIcon(mTaskTabs->indexOf(mLogPage), workbenchIcon(WorkbenchIconId::Logs, palette()));
  updateDockMetrics();
  const auto iconSize = AppTheme::scaled(20, mUiScalePercent);
  mEditHistoryList->setIconSize(QSize(iconSize, iconSize));
  mShownHistoryPosition = -1;
  updateEditActions();
  updateTaskLabels();
  mViewport->update();
}

void MainWindow::applyUiScale(const int scalePercent, const bool persist) {
  const int previousScalePercent = mUiScalePercent;
  mUiScalePercent = std::clamp(scalePercent, 90, 150);
  AppTheme::apply(*qApp, mUiScalePercent, persist);
  updateDockMetrics();
  const QSize iconSize(AppTheme::scaled(20, mUiScalePercent),
                       AppTheme::scaled(20, mUiScalePercent));
  for (QToolBar *toolbar : findChildren<QToolBar *>()) {
    toolbar->setIconSize(iconSize);
    for (QToolButton *button : toolbar->findChildren<QToolButton *>()) {
      if (button->objectName() == QStringLiteral("qt_toolbar_ext_button")) {
        AppLanguage::bind(button, "accessibleName", AppLanguage::source("更多操作"));
        AppLanguage::bind(button, "toolTip", AppLanguage::source("更多操作"));
        continue;
      }
      if (button->defaultAction() || button->menu()) {
        button->setMinimumHeight(AppTheme::scaled(32, mUiScalePercent));
        // An explicit square minimum overrides Qt's intrinsic label/menu
        // width. Prefer whole buttons in overflow over squeezed captions.
        const bool natural = toolbar == mRenderToolbar || toolbar == mSelectionToolbar ||
            button->toolButtonStyle() == Qt::ToolButtonTextBesideIcon;
        button->setMinimumWidth(natural ? 0 : AppTheme::scaled(32, mUiScalePercent));
        button->setAutoRaise(true);
      }
    }
  }
  if (mProjectTree)
    mProjectTree->setIconSize(QSize(AppTheme::scaled(16, mUiScalePercent), AppTheme::scaled(16, mUiScalePercent)));
  if (mTaskTabs)
    mTaskTabs->setIconSize(QSize(AppTheme::scaled(16, mUiScalePercent), AppTheme::scaled(16, mUiScalePercent)));
  refreshThemePresentation();
  adaptDefaultDocks(previousScalePercent);
  if (mBrushRadiusSpin != nullptr) {
    mBrushRadiusSpin->setMinimumWidth(AppTheme::scaled(86, mUiScalePercent));
    mBrushRadiusSpin->setMaximumWidth(AppTheme::scaled(120, mUiScalePercent));
  }
  updateScaleStatus();
  if (mAutoScaleAction != nullptr) {
    mAutoScaleAction->setChecked(mAutomaticUiScale);
  }
  if (mScaleActionGroup != nullptr) {
    for (QAction *action : mScaleActionGroup->actions()) {
      action->setChecked(!mAutomaticUiScale &&
                         action->data().toInt() == mUiScalePercent);
    }
  }
}

void MainWindow::setAutomaticUiScale(const bool automatic, const bool persist) {
  mAutomaticUiScale = automatic;
  if (persist) {
    AppTheme::saveScaleMode(automatic ? UiScaleMode::Automatic
                                      : UiScaleMode::Manual);
  }
  if (automatic) {
    refreshAutomaticUiScale();
    scheduleDockAdaptation();
  } else {
    applyUiScale(mUiScalePercent, false);
  }
}

void MainWindow::refreshAutomaticUiScale() {
  if (!mAutomaticUiScale) {
    updateScaleStatus();
    return;
  }
  QScreen *activeScreen = screen();
  if (activeScreen == nullptr) {
    activeScreen = QGuiApplication::primaryScreen();
  }
  const QSize availableSize = activeScreen == nullptr
                                  ? QSize{}
                                  : activeScreen->availableGeometry().size();
  const int recommended = AppTheme::recommendedScalePercent(
      availableSize, size(),
      activeScreen == nullptr ? 1.0 : activeScreen->devicePixelRatio());
  if (recommended != mUiScalePercent) {
    applyUiScale(recommended, false);
  } else {
    updateScaleStatus();
  }
}

void MainWindow::scheduleAutomaticUiScale() {
  if (mAutomaticUiScale && mUiAdaptTimer != nullptr) {
    mUiAdaptTimer->start();
  } else {
    updateScaleStatus();
  }
}

void MainWindow::updateScaleStatus() {
  if (mScaleStatus == nullptr) {
    return;
  }
  mScaleStatus->setText(QStringLiteral("%1 %2% · %3×%4")
                            .arg(mAutomaticUiScale ? QCoreApplication::translate("Workbench", "自动")
                                                   : QCoreApplication::translate("Workbench", "手动"))
                            .arg(mUiScalePercent)
                            .arg(width())
                            .arg(height()));
  AppLanguage::bind(mScaleStatus, "toolTip", AppLanguage::source("视图 > 显示与适配，可切换自动缩放或窗口分辨率"));
}

void MainWindow::applyWindowResolution(const QSize &requestedSize) {
  QScreen *activeScreen = screen();
  if (activeScreen == nullptr) {
    activeScreen = QGuiApplication::primaryScreen();
  }
  if (activeScreen == nullptr) {
    return;
  }

  const QRect available = activeScreen->availableGeometry();
  updateEffectiveWindowMinimum();
  const QSize capacity = AppTheme::effectiveWindowMinimum(available.size(), available.size(), mainWindowFrameMargins(*this));
  const QSize fitted = AppTheme::fitWindowResolution(
      requestedSize, capacity, minimumSize());
  showNormal();
  resize(fitted);
  centerWindowFrame(*this, available);
  scheduleAutomaticUiScale();
  statusBar()->showMessage(QCoreApplication::translate("Workbench", "窗口已调整为 %1 × %2")
                               .arg(fitted.width())
                               .arg(fitted.height()),
                           3500);
}

void MainWindow::fitWindowToScreen() {
  QScreen *activeScreen = screen();
  if (activeScreen == nullptr) {
    activeScreen = QGuiApplication::primaryScreen();
  }
  if (activeScreen == nullptr) {
    return;
  }
  const QSize available = activeScreen->availableGeometry().size();
  const QSize automaticSize(qRound(available.width() * 0.92),
                            qRound(available.height() * 0.90));
  setAutomaticUiScale(true, true);
  applyWindowResolution(automaticSize);
}

void MainWindow::updateEditActions() {
  const bool baseInteractive = !mSelectionBusy && !mRecoveryBlocked &&
                               !mProcessSupervisor.isRunning() &&
                               !mViewport->editToolsLocked();
  const bool modelInteractive = baseInteractive && mModelReady;
  const bool modelNavigationAvailable = !mSelectionBusy && mModelReady;
  const bool pointInteractive = baseInteractive && mSceneReady;
  updateSceneVisibilityActions();
  // Observations are navigable even before a full editable source is ready.
  // Do not use model-selection eligibility to hide the navigation controls.
  const bool anyScene = mViewport->visibleModelAvailable() ||
      mViewport->visibleSceneObjectCount() > 0 || mModelReady || mSceneReady;
  // Eye toggles change drawable/editable content, not the viewport canvas.
  // Retained (possibly all-hidden) objects still own this toolbar row; hiding
  // it changes the QOpenGLWidget aspect and moves the observed scene even
  // though the camera target, distance and orbit have not changed.
  // A dataset can produce its first sparse observation asynchronously. Reserve
  // this row when the dataset is associated, not when its first points arrive.
  // Individual actions still depend on actual model/edit eligibility below.
  const bool sceneToolsPresent = anyScene || mViewport->sceneObjectCount() > 0 ||
                                 !mWorkspace.datasetPath().isEmpty();
  if (mInspectAction == nullptr) {
    return;
  }
  if (mRenderToolbar != nullptr) {
    mRenderToolbar->setVisible(sceneToolsPresent);
  }
  if (mSelectionToolbar != nullptr) {
    mSelectionToolbar->setVisible(sceneToolsPresent);
  }
  if (mEditToolbar != nullptr) {
    mEditToolbar->setVisible(sceneToolsPresent);
  }
  mInspectAction->setEnabled(!mSelectionBusy && anyScene);
  mFindModelAction->setEnabled(!mSelectionBusy &&
      (modelNavigationAvailable || mViewport->visibleSceneObjectCount() > 0));
  mExportModelAction->setEnabled(!mSelectionBusy && mViewport->canOpenModelExport() && !mRecoveryBlocked &&
      !mProcessSupervisor.isRunning() && !mViewport->modelTransformActive());
  mMoveModelAction->setEnabled(modelInteractive);
  mRotateModelAction->setEnabled(modelInteractive);
  mScaleModelAction->setEnabled(modelInteractive);
  mRectangleAction->setEnabled(pointInteractive);
  mLassoAction->setEnabled(pointInteractive);
  mBrushAction->setEnabled(pointInteractive);
  if (mBrushRadiusSpin != nullptr) {
    if (auto *radius = mSelectionToolbar->findChild<QWidgetAction *>(QStringLiteral("brushRadiusAction")))
      radius->setEnabled(pointInteractive && mBrushAction->isChecked());
  }
  mVisibleOnlyAction->setEnabled(pointInteractive);
  mClearSelectionAction->setEnabled(
      baseInteractive && (mModelSelected || mSelectedPointCount > 0));
  mInvertSelectionAction->setEnabled(pointInteractive);
  mDeleteSelectionAction->setEnabled(pointInteractive &&
                                     mSelectedPointCount > 0);
  updateEditHistory(baseInteractive);
  mExportCropAction->setEnabled(pointInteractive && mDeletedPointCount > 0);
  mSourceCloudCropAction->setEnabled(canCropSourceCloud());
  updateEditStatus();
}

void MainWindow::updateEditStatus() {
  if (mEditStatus != nullptr) {
    mEditStatus->setVisible(mViewport->visibleModelAvailable() || mModelReady || mSceneReady || mSelectionBusy);
    if (mViewport->editToolsLocked()) {
      mEditStatus->setText(QCoreApplication::translate("Workbench", "工具已锁定"));
    } else if (mSelectionBusy) {
      mEditStatus->setText(QCoreApplication::translate("Workbench", "正在计算选择"));
    } else if (mModelSelected) {
      mEditStatus->setText(QCoreApplication::translate("Workbench", "模型已选 | 自由移动"));
    } else {
      mEditStatus->setText(QCoreApplication::translate("Workbench", "选择 %1 | 删除 %2")
                               .arg(mSelectedPointCount)
                               .arg(mDeletedPointCount));
    }
  }
}

void MainWindow::rebuildProjectTree() {
  if (mPreserveProjectTree) {
    syncProjectTreeVisibility();
    syncProjectTreeSelection();
    return;
  }
  const QStringList retainedTreeIds = selectedSceneTreeIds();
  const QSignalBlocker blocker(mProjectTree);
  mProjectTree->clear();
  const QString projectName = mWorkspace.hasProject()
                                  ? mWorkspace.projectName()
                                  : QCoreApplication::translate("Workbench", "未打开工程");
  auto *root = new QTreeWidgetItem(mProjectTree, {projectName});
  setWorkbenchTreeIcon(root, WorkbenchIconId::Folder, mProjectTree->palette());
  root->setData(0, Qt::UserRole, mWorkspace.rootPath());

  auto *dataset = new QTreeWidgetItem(root, {QCoreApplication::translate("Workbench", "数据集")});
  if (!mWorkspace.datasetPath().isEmpty()) {
    dataset->setText(0, QCoreApplication::translate("Workbench", "数据集") + QStringLiteral(" · ") +
        managedDisplayName(mWorkspace.datasetPath()));
    dataset->setToolTip(0, QDir::toNativeSeparators(mWorkspace.datasetPath()));
  }
  setWorkbenchTreeIcon(dataset, WorkbenchIconId::Dataset, mProjectTree->palette());
  dataset->setData(0, Qt::UserRole, mWorkspace.datasetPath());
  dataset->setData(0, Qt::UserRole + 1, QStringLiteral("dataset"));
  auto *datasetState = new QTreeWidgetItem(
      dataset, {mWorkspace.datasetPath().isEmpty()
                    ? QCoreApplication::translate("Workbench", "未导入")
                    : QCoreApplication::translate("Workbench", "图像 %1").arg(mWorkspace.imageCount())});
  datasetState->setData(0, Qt::UserRole + 1, QStringLiteral("dataset"));
  setWorkbenchTreeIcon(datasetState, WorkbenchIconId::Image, mProjectTree->palette());

  auto *reconstruction = new QTreeWidgetItem(root, {QCoreApplication::translate("Workbench", "重建")});
  reconstruction->setData(0, Qt::UserRole + 1,
                          QStringLiteral("reconstruction"));
  setWorkbenchTreeIcon(reconstruction, WorkbenchIconId::Reconstruct, mProjectTree->palette());
  const bool hasSparse = hasRecognizedColmapScene(mWorkspace.datasetPath());
  auto *reconstructionState = new QTreeWidgetItem(
      reconstruction, {hasSparse ? QCoreApplication::translate("Workbench", "COLMAP sparse")
                                 : QCoreApplication::translate("Workbench", "未检测到稀疏重建")});
  reconstructionState->setData(0, Qt::UserRole + 1,
                               QStringLiteral("reconstruction"));
  setWorkbenchTreeIcon(reconstructionState,
      hasSparse ? WorkbenchIconId::Points : WorkbenchIconId::Info, mProjectTree->palette());

  auto *scene = new QTreeWidgetItem(root, {QCoreApplication::translate("Workbench", "场景")});
  setWorkbenchTreeIcon(scene, WorkbenchIconId::Scene, mProjectTree->palette());
  scene->setData(0, Qt::UserRole, mWorkspace.scenePath());
  scene->setData(0, Qt::UserRole + 1, QStringLiteral("scene"));
  if (mWorkspace.sceneObjects().isEmpty()) {
    new QTreeWidgetItem(scene, {QCoreApplication::translate("Workbench", "未导入")});
  }
  const auto origins = glbImport::layers(mWorkspace);
  for (const auto &object : mWorkspace.sceneObjects()) {
    const QString scanName=object.e57Station.value("name").toString();
    const QString title=!object.lasCloud.isEmpty()?object.lasCloud.value("name").toString():!object.textCloud.isEmpty()?object.textCloud.value("name").toString():object.e57Station.isEmpty()?QFileInfo(object.path).fileName():
      scanName.isEmpty()?QCoreApplication::translate("Workbench","扫描站 %1").arg(object.e57Station.value("index").toInt()):scanName;
    const QString tile=object.e57Station.value("cropTile").toString();
    auto *item = new QTreeWidgetItem(scene, {tile.isEmpty()?title:title+QStringLiteral(" · ")+tile});
    item->setData(0, Qt::UserRole, object.path);
    item->setData(0, Qt::UserRole + 1, QStringLiteral("scene"));
    item->setData(0, Qt::UserRole + 2, object.id);
    setWorkbenchTreeIcon(item, WorkbenchIconId::ImportModel, mProjectTree->palette());
    item->setToolTip(0, object.e57Station.isEmpty()?QDir::toNativeSeparators(object.path):e57StationDetails(object.e57Station));
    if(!object.textCloud.isEmpty()||!object.lasCloud.isEmpty()){
      const auto &m=object.lasCloud.isEmpty()?object.textCloud:object.lasCloud;
      const auto range=m.value("intensityRange").toArray();
      QString tip=object.lasCloud.isEmpty()?QCoreApplication::translate("Workbench","文本点云 · %1 个点").arg(m.value("pointCount").toInteger()):
          QCoreApplication::translate("Workbench","LAS 1.%1 · 点记录格式 %2 · %3 个点").arg(m.value("minorVersion").toInt()).arg(m.value("pointFormat").toInt()).arg(m.value("pointCount").toInteger());
      if (m.value("ptxSource").toObject().value("schema")=="gsw.ptx_source/1") tip=ptxStationSummary(m);
      if(range.size()==2)tip+=QLatin1Char('\n')+QCoreApplication::translate("Workbench","原始强度：%1 至 %2；有效值 %3")
          .arg(QString::number(range[0].toDouble(),'g',17),QString::number(range[1].toDouble(),'g',17)).arg(m.value("validIntensityCount").toInteger());
      item->setToolTip(0,tip);
    }
    if (const auto r = origins.value(object.id).toObject(); !r.isEmpty()) {
      const auto info = glbImport::description(r, object.id, object.path);
      item->setText(0, QCoreApplication::translate("Workbench", "%1 → PLY 工作副本 [%2]")
          .arg(r.value("sourceName").toString(), object.id.left(8)));
      item->setToolTip(0, info);
      item->setData(0, Qt::AccessibleDescriptionRole, info);
    }
    item->setCheckState(1, object.visible ? Qt::Checked : Qt::Unchecked);
    item->setToolTip(1, object.visible
        ? QCoreApplication::translate("Workbench", "隐藏模型（仅视口）")
        : QCoreApplication::translate("Workbench", "显示模型（仅视口）"));
    item->setData(1, Qt::AccessibleTextRole, object.visible
        ? QCoreApplication::translate("Workbench", "模型可见")
        : QCoreApplication::translate("Workbench", "模型已隐藏"));
    if (object.id == mWorkspace.activeSceneId())
      mProjectTree->setCurrentItem(item, 0, QItemSelectionModel::NoUpdate);
  }
  if (mCameraCount > 0) {
    auto *cameras = new QTreeWidgetItem(
        scene,
        {QCoreApplication::translate("Workbench", "相机位姿 %1%2")
             .arg(mCameraCount)
             .arg(mCameraDisplayDecimated ? QCoreApplication::translate("Workbench", "（抽稀显示）")
                                          : QString())});
    cameras->setData(0, Qt::UserRole, mCameraSourcePath);
    cameras->setData(0, Qt::UserRole + 1, QStringLiteral("scene"));
    setWorkbenchTreeIcon(cameras, WorkbenchIconId::Camera, mProjectTree->palette());
    if (mInvalidCameraCount > 0) {
      cameras->setToolTip(
          0,
          QCoreApplication::translate("Workbench", "已跳过 %1 个无效相机条目").arg(mInvalidCameraCount));
    }
  } else if (!mCameraTrajectoryError.isEmpty()) {
    auto *cameras =
        new QTreeWidgetItem(scene, {QCoreApplication::translate("Workbench", "相机位姿不可用")});
    cameras->setData(0, Qt::UserRole, mCameraSourcePath);
    cameras->setData(0, Qt::UserRole + 1, QStringLiteral("scene"));
    cameras->setToolTip(0, mCameraTrajectoryError);
    setWorkbenchTreeIcon(cameras, WorkbenchIconId::Warning, mProjectTree->palette());
  }

  auto *jobs = new QTreeWidgetItem(root, {QCoreApplication::translate("Workbench", "任务")});
  setWorkbenchTreeIcon(jobs, WorkbenchIconId::Tasks, mProjectTree->palette());
  jobs->setData(0, Qt::UserRole + 1, QStringLiteral("tasks"));
  QString taskState = QCoreApplication::translate("Workbench", "空闲");
  if (mProcessSupervisor.isRunning()) {
    taskState = mProcessSupervisor.activeTask();
  } else if (mTaskTable->rowCount() > 0) {
    taskState = QCoreApplication::translate("Workbench", "历史 %1 项").arg(mTaskTable->rowCount());
  }
  auto *jobState = new QTreeWidgetItem(
      jobs, {taskState});
  jobState->setData(0, Qt::UserRole + 1, QStringLiteral("tasks"));

  root->setExpanded(true);
  dataset->setExpanded(true);
  scene->setExpanded(true);
  syncProjectTreeSelection();
  for (QTreeWidgetItemIterator it(mProjectTree); *it; ++it) {
    const QString id = (*it)->data(0, Qt::UserRole + 2).toString();
    if (retainedTreeIds.contains(id) && (!mViewport->sceneObjectVisible(id) ||
        mViewport->selectedSceneIds().isEmpty())) (*it)->setSelected(true);
  }
  updateSceneVisibilityActions();
}

void MainWindow::syncProjectTreeSelection() {
  if (!mProjectTree || !mViewport || mPreserveSceneTreeSelection) return;
  const QSignalBlocker blocker(mProjectTree);
  const QStringList ids = mViewport->selectedSceneIds();
  const QString activeId = mViewport->activeSceneId();
  for (QTreeWidgetItemIterator it(mProjectTree); *it; ++it) {
    auto *item = *it;
    const QString id = item->data(0, Qt::UserRole + 2).toString();
    item->setSelected(!id.isEmpty() && ids.contains(id));
    if (!mPreserveProjectTree && !activeId.isEmpty() && id == activeId) {
      mProjectTree->setCurrentItem(item, 0, QItemSelectionModel::NoUpdate);
    }
  }
  updateSceneVisibilityActions();
}

QStringList MainWindow::selectedSceneTreeIds() const {
  QStringList ids;
  if (!mProjectTree) return ids;
  for (const auto *item : mProjectTree->selectedItems()) {
    const QString id = item->data(0, Qt::UserRole + 2).toString();
    if (!id.isEmpty()) ids.append(id);
  }
  return ids;
}

void MainWindow::syncProjectTreeVisibility() {
  if (!mProjectTree) return;
  const QSignalBlocker blocker(mProjectTree);
  const auto objects = mWorkspace.sceneObjects();
  const bool enabled = !mProcessSupervisor.isRunning() && !mSelectionBusy &&
      !mViewport->modelTransformActive() && !mRecoveryBlocked;
  for (QTreeWidgetItemIterator it(mProjectTree); *it; ++it) {
    auto *item = *it;
    const QString id = item->data(0, Qt::UserRole + 2).toString();
    const auto found = std::find_if(objects.cbegin(), objects.cend(),
        [&](const auto &object) { return object.id == id; });
    if (found == objects.cend()) continue;
    item->setCheckState(1, found->visible ? Qt::Checked : Qt::Unchecked);
    item->setToolTip(1, found->visible
        ? QCoreApplication::translate("Workbench", "隐藏模型（仅视口）")
        : QCoreApplication::translate("Workbench", "显示模型（仅视口）"));
    item->setData(1, Qt::AccessibleTextRole, found->visible
        ? QCoreApplication::translate("Workbench", "模型可见")
        : QCoreApplication::translate("Workbench", "模型已隐藏"));
    item->setData(1, Qt::UserRole, enabled);
  }
  updateSceneVisibilityActions();
}

void MainWindow::updateSceneVisibilityActions() {
  if (!mShowSelectedModelsAction || !mProjectTree) return;
  const bool available = !mProcessSupervisor.isRunning() && !mSelectionBusy &&
      !mViewport->modelTransformActive() && !mRecoveryBlocked;
  const QSignalBlocker blocker(mProjectTree);
  for (QTreeWidgetItemIterator it(mProjectTree); *it; ++it)
    if (!(*it)->data(0, Qt::UserRole + 2).toString().isEmpty())
      (*it)->setData(1, Qt::UserRole, available);
  const auto selected = selectedSceneTreeIds();
  bool selectedVisible = false, selectedHidden = false, anyHidden = false;
  bool intensityAvailable=false, textIntensity=false, intensityChecked=false;
  for (const auto &object : mWorkspace.sceneObjects()) {
    if(object.id==mWorkspace.activeSceneId()){
      intensityAvailable=object.e57Station.value("hasIntensity").toBool();
      textIntensity=object.textCloud.value("hasIntensity").toBool()||object.lasCloud.value("hasIntensity").toBool();intensityChecked=object.intensityView;
    }
    anyHidden |= !object.visible;
    if (!selected.contains(object.id)) continue;
    selectedVisible |= object.visible;
    selectedHidden |= !object.visible;
  }
  mShowSelectedModelsAction->setEnabled(available && selectedHidden);
  mHideSelectedModelsAction->setEnabled(available && selectedVisible);
  mIsolateSelectedModelsAction->setEnabled(available && !selected.isEmpty());
  mShowAllModelsAction->setEnabled(available && anyHidden);
  if(mE57IntensityAction) {
    mE57IntensityAction->setVisible(intensityAvailable);
    mE57IntensityAction->setEnabled(available&&intensityAvailable);
    mE57IntensityAction->setChecked(intensityAvailable&&intensityChecked);
  }
  if(mTextIntensityAction){
    mTextIntensityAction->setVisible(textIntensity);mTextIntensityAction->setEnabled(available&&textIntensity);
    mTextIntensityAction->setChecked(textIntensity&&intensityChecked);
  }
}

void MainWindow::setSceneVisibility(const QStringList &ids, const bool visible) {
  if (ids.isEmpty()) return;
  if (mProcessSupervisor.isRunning() || mSelectionBusy ||
      mViewport->modelTransformActive() || mRecoveryBlocked) {
    syncProjectTreeVisibility();
    return;
  }
  QScopedValueRollback<bool> preserveTree(mPreserveProjectTree, true);
  QScopedValueRollback<bool> preserveSelection(mPreserveSceneTreeSelection, true);
  mWorkspace.setSceneObjectVisibility(ids, visible);
  syncProjectTreeVisibility();
}

void MainWindow::isolateSceneTreeSelection() {
  const QStringList ids = selectedSceneTreeIds();
  if (ids.isEmpty() || mProcessSupervisor.isRunning() || mSelectionBusy ||
      mViewport->modelTransformActive() || mRecoveryBlocked) return;
  QScopedValueRollback<bool> preserveTree(mPreserveProjectTree, true);
  QScopedValueRollback<bool> preserveSelection(mPreserveSceneTreeSelection, true);
  mWorkspace.isolateSceneObjects(ids);
  syncProjectTreeVisibility();
}

} // namespace gsw
