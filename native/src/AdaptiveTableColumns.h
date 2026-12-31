#pragma once

#include <QAbstractItemModel>
#include <QEvent>
#include <QFontMetrics>
#include <QHash>
#include <QHeaderView>
#include <QMouseEvent>
#include <QScopedValueRollback>
#include <QStyle>
#include <QStyleOptionHeader>
#include <QTableWidget>
#include <QTimer>
#include <QVector>
#include <algorithm>

namespace gsw {
namespace table_detail {

// Fixed-schema tables only. Sample a bounded prefix, not the entire model.
class AdaptiveColumns final : public QObject {
public:
  AdaptiveColumns(QTableWidget *table, int flexibleColumn,
                  const QHash<int, QString> &samples, const QHash<int, int> &minimums)
      : QObject(table), mTable(table), mFlexible(flexibleColumn),
        mSamples(samples), mMinimums(minimums) {
    auto *header = table->horizontalHeader();
    table->setSizeAdjustPolicy(QAbstractScrollArea::AdjustIgnored);
    table->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    table->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    header->setStretchLastSection(false);
    header->setSectionResizeMode(QHeaderView::Interactive);
    table->installEventFilter(this);
    table->viewport()->installEventFilter(this);
    header->installEventFilter(this);
    mHeaderViewport->installEventFilter(this);
    connect(table->model(), &QAbstractItemModel::headerDataChanged, this,
            [this](Qt::Orientation orientation) {
              if (orientation == Qt::Horizontal) schedule();
            });
    connect(table->model(), &QAbstractItemModel::modelReset, this, &AdaptiveColumns::schedule);
    connect(table->model(), &QAbstractItemModel::dataChanged, this, [this](const QModelIndex &first) {
      if (first.row() < SampleRows) schedule();
    });
    connect(table->model(), &QAbstractItemModel::rowsInserted, this, &AdaptiveColumns::schedule);
    connect(table->model(), &QAbstractItemModel::rowsRemoved, this, &AdaptiveColumns::schedule);
    connect(header, &QHeaderView::sectionCountChanged, this, &AdaptiveColumns::schedule);
    connect(header, &QHeaderView::sortIndicatorChanged, this, &AdaptiveColumns::schedule);
    connect(header, &QHeaderView::geometriesChanged, this, &AdaptiveColumns::schedule);
    connect(header, &QHeaderView::sectionResized, this, [this](int column, int oldSize, int size) {
      // Interactive resizes (including explicit restored widths) express a
      // preference. Never learn our own fill, a style floor or a hide/show.
      if (mFitting || !mReady || oldSize <= 0 || size <= 0 || column < 0) return;
      mPreferred.insert(column, size);
      schedule();
    });
    schedule();
  }

private:
  bool eventFilter(QObject *watched, QEvent *event) override {
    if (watched == mHeaderViewport) {
      // Never fight the pointer with a new minimum or a reallocated flexible
      // column mid-drag. The queued pass runs after Qt handles the release.
      if (event->type() == QEvent::MouseButtonPress &&
          static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton)
        mDragging = true;
      if (mDragging && (event->type() == QEvent::MouseButtonRelease ||
                        event->type() == QEvent::UngrabMouse || event->type() == QEvent::Hide)) {
        mDragging = false;
        schedule();
      }
      return false;
    }
    switch (event->type()) {
    case QEvent::Show:
    case QEvent::Resize:
    case QEvent::LanguageChange:
    case QEvent::FontChange:
    case QEvent::StyleChange:
    case QEvent::DevicePixelRatioChange:
      schedule();
      break;
    default:
      break;
    }
    return false;
  }

  void schedule() {
    if (mQueued || mDragging) return;
    mQueued = true;
    QTimer::singleShot(0, this, [this] {
      mQueued = false;
      if (!mDragging && mTable->isVisible()) fit();
    });
  }

  static constexpr int SampleRows = 6;

  int headerWidth(int column) const {
    auto *header = mTable->horizontalHeader();
    const auto *style = header->style();
    QStyleOptionHeader option;
    option.initFrom(header);
    option.orientation = Qt::Horizontal;
    option.section = column;
    option.text = mTable->model()->headerData(column, Qt::Horizontal).toString();
    const bool sorted = header->isSortIndicatorShown() && header->sortIndicatorSection() == column;
    if (sorted) option.sortIndicator = header->sortIndicatorOrder() == Qt::AscendingOrder
        ? QStyleOptionHeader::SortDown : QStyleOptionHeader::SortUp;
    const auto specifiedFont = mTable->model()->headerData(column, Qt::Horizontal, Qt::FontRole);
    QFont font = specifiedFont.isValid() ? qvariant_cast<QFont>(specifiedFont).resolve(header->font())
                                         : header->font();
    font.setBold(true);
    const int ink = QFontMetrics(font, header).horizontalAdvance(option.text);
    const int hint = header->sectionSizeHint(column);
    option.rect = QRect(0, 0, std::max(hint, header->defaultSectionSize()), header->height());
    const auto label = style->subElementRect(QStyle::SE_HeaderLabel, &option, header);
    const int margin = style->pixelMetric(QStyle::PM_HeaderMargin, &option, header);
    const int mark = sorted ? style->pixelMetric(QStyle::PM_HeaderMarkSize, &option, header) + margin : 0;
    const int padding = std::max({option.rect.width() - label.width(), 2 * margin + mark,
                                  header->fontMetrics().height() + mark});
    return std::max(hint, ink + padding);
  }

  void fit() {
    const QScopedValueRollback<bool> guard(mFitting, true);
    auto *header = mTable->horizontalHeader();
    const auto fm = mTable->fontMetrics();
    const int padding = 2 * (mTable->style()->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, mTable) + 1)
        + int(mTable->showGrid());
    const int cap = 24 * fm.horizontalAdvance(QLatin1Char('0'));
    const int columns = header->count();
    const int sampleRows = std::min(SampleRows, mTable->rowCount());
    QVector<int> widths(columns);
    int remaining = mTable->viewport()->width();
    for (int i = 0; i < columns; ++i) {
      if (header->isSectionHidden(i)) continue;
      int floor = std::max(headerWidth(i), mMinimums.value(i));
      int sample = fm.horizontalAdvance(mSamples.value(i));
      for (int row = 0; row < sampleRows; ++row) {
        if (const auto *editor = mTable->cellWidget(row, i))
          floor = std::max(floor, editor->minimumSizeHint().width() + int(mTable->showGrid()));
        if (const auto *item = mTable->item(row, i)) {
          // Long paths and report JSON should not produce screen-wide columns.
          const auto width = fm.size(0, item->text().left(96)).width();
          sample = std::max(sample, std::min(cap, width));
        }
      }
      widths[i] = std::max(floor, mPreferred.value(i, sample + padding));
      remaining -= widths[i];
    }
    if (remaining > 0 && mFlexible >= 0 && mFlexible < columns &&
        !mPreferred.contains(mFlexible) && !header->isSectionHidden(mFlexible))
      widths[mFlexible] += remaining;
    for (int i = 0; i < columns; ++i)
      if (widths[i] > 0 && header->sectionSize(i) != widths[i]) header->resizeSection(i, widths[i]);
    mReady = true;
  }

  QTableWidget *mTable;
  QWidget *const mHeaderViewport = mTable->horizontalHeader()->viewport();
  int mFlexible;
  QHash<int, QString> mSamples;
  QHash<int, int> mMinimums;
  QHash<int, int> mPreferred;
  bool mFitting = false, mReady = false, mQueued = false, mDragging = false;
};

} // namespace table_detail

// Install once per table. Sizes are logical pixels. -1 leaves surplus space
// unused; dragging the flexible column also opts it out of automatic fill.
inline void installAdaptiveColumns(QTableWidget *table, int flexibleColumn,
                                   const QHash<int, QString> &sampleText = {},
                                   const QHash<int, int> &minimumWidths = {}) {
  new table_detail::AdaptiveColumns(table, flexibleColumn, sampleText, minimumWidths);
}
} // namespace gsw
