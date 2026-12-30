#pragma once

#include "AppLanguage.h"
#include "AppTheme.h"

#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPersistentModelIndex>
#include <QPushButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>
#include <functional>

namespace gsw {

// Keep search results separate from the project tree's selection and Shift anchor.
// Use the tree's display names and recorded paths, including hidden models.
inline void openLayerFinder(QWidget *window, QTreeWidget *tree, int scale,
                            const std::function<void(const QModelIndex &)> &locate) {
  auto *dialog = new QDialog(window);
  dialog->setObjectName(QStringLiteral("layerFinder"));
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(QCoreApplication::translate("Workbench", "查找图层"));
  dialog->resize(AppTheme::scaled(820, scale), AppTheme::scaled(440, scale));
  auto *layout = new QVBoxLayout(dialog);
  auto *query = new QLineEdit(dialog);
  query->setObjectName(QStringLiteral("layerQuery"));
  query->setClearButtonEnabled(true);
  query->setPlaceholderText(QCoreApplication::translate("Workbench", "图层名称、完整 ID 或模型路径"));
  query->setAccessibleName(query->placeholderText());
  layout->addWidget(query);
  auto *hint = new QLabel(QCoreApplication::translate("Workbench",
      "完整 ID 优先。定位只滚动并标记工程树中的行，保留选择和视角。"), dialog);
  hint->setWordWrap(true);
  layout->addWidget(hint);

  auto *matches = new QTreeWidget(dialog);
  matches->setObjectName(QStringLiteral("layerMatches"));
  matches->setAccessibleName(dialog->windowTitle());
  matches->setRootIsDecorated(false);
  matches->setUniformRowHeights(true);
  matches->setTextElideMode(Qt::ElideMiddle);
  matches->setSelectionMode(QAbstractItemView::SingleSelection);
  matches->setHeaderLabels({QCoreApplication::translate("Workbench", "图层名称"),
      QCoreApplication::translate("Workbench", "图层 ID"),
      QCoreApplication::translate("Workbench", "视口显示"),
      QCoreApplication::translate("Workbench", "模型路径")});
  matches->setColumnWidth(0, AppTheme::scaled(145, scale));
  matches->setColumnWidth(1, AppTheme::scaled(190, scale));
  matches->setColumnWidth(2, AppTheme::scaled(134, scale));
  layout->addWidget(matches, 1);
  const auto unknown = QCoreApplication::translate("Workbench", "未知");
  for (QTreeWidgetItemIterator it(tree); *it; ++it) {
    const QString id = (*it)->data(0, Qt::UserRole + 2).toString();
    if (id.isEmpty()) continue;
    const QString name = (*it)->text(0);
    const QString path = QDir::toNativeSeparators((*it)->data(0, Qt::UserRole).toString());
    auto *row = new QTreeWidgetItem(matches, {name.isEmpty() ? unknown : name, id,
        (*it)->data(1, Qt::AccessibleTextRole).toString(), path.isEmpty() ? unknown : path});
    row->setData(0, Qt::UserRole, QVariant::fromValue(QPersistentModelIndex(tree->indexFromItem(*it))));
    for (int col : {0, 1, 3})
      row->setToolTip(col, QStringLiteral("<pre>%1</pre>").arg(row->text(col).toHtmlEscaped()));
    // Preserve the project tree's localized distinction between the GLB and its working PLY.
    const auto description = (*it)->data(0, Qt::AccessibleDescriptionRole).toString();
    if (!description.isEmpty()) {
      row->setData(0, Qt::AccessibleDescriptionRole, description);
      row->setToolTip(0, QStringLiteral("<pre>%1</pre>").arg(description.toHtmlEscaped()));
    }
  }
  auto *path = new QLineEdit(dialog);
  path->setObjectName(QStringLiteral("layerPath"));
  path->setReadOnly(true);
  path->setPlaceholderText(QCoreApplication::translate("Workbench", "选择一个结果以查看完整路径"));
  path->setAccessibleName(matches->headerItem()->text(3));
  layout->addWidget(path);
  auto *footer = new QHBoxLayout;
  auto *status = new QLabel(dialog);
  status->setObjectName(QStringLiteral("layerSearchStatus"));
  status->setWordWrap(true);
  footer->addWidget(status, 1);
  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, dialog);
  auto *jump = buttons->addButton(QCoreApplication::translate("Workbench", "在工程树中定位"),
                                  QDialogButtonBox::AcceptRole);
  jump->setObjectName(QStringLiteral("locateLayer"));
  jump->setDefault(true);
  footer->addWidget(buttons);
  layout->addLayout(footer);

  QObject::connect(matches, &QTreeWidget::itemSelectionChanged, dialog, [=] {
    const auto selected = matches->selectedItems();
    jump->setEnabled(!selected.isEmpty());
    path->setText(selected.isEmpty() ? QString() : selected.first()->text(3));
    path->setCursorPosition(0);
  });
  const auto search = [=](const QString &input) {
    const QString text = input.trimmed();
    const QString fragment = QString(text).replace(QLatin1Char('\\'), QLatin1Char('/'));
    matches->clearSelection();
    matches->setCurrentItem(nullptr);
    jump->setEnabled(false);
    path->clear();
    QTreeWidgetItem *exact = nullptr;
    for (int i = 0; i < matches->topLevelItemCount(); ++i) {
      auto *row = matches->topLevelItem(i);
      if (row->text(1) == text) { exact = row; break; }
    }
    int count = 0;
    QTreeWidgetItem *only = nullptr;
    for (int i = 0; i < matches->topLevelItemCount(); ++i) {
      auto *row = matches->topLevelItem(i);
      const auto source = row->data(0, Qt::UserRole).value<QPersistentModelIndex>();
      const QString modelPath = source.data(Qt::UserRole).toString();
      const bool show = exact ? row == exact : !text.isEmpty() &&
          (source.data().toString().contains(text, Qt::CaseInsensitive) ||
           modelPath.contains(text, Qt::CaseInsensitive) ||
           QDir::fromNativeSeparators(modelPath).contains(fragment, Qt::CaseInsensitive));
      row->setHidden(!show);
      if (show) { ++count; only = row; }
    }
    if (count == 1) matches->setCurrentItem(only);
    matches->scrollToTop();
    status->setText(!matches->topLevelItemCount() ? QCoreApplication::translate("Workbench", "当前工程没有模型图层。")
        : text.isEmpty() ? QCoreApplication::translate("Workbench", "输入名称、完整 ID 或路径来查找图层。")
        : !count ? QCoreApplication::translate("Workbench", "没有匹配的图层。")
                 : QCoreApplication::translate("Workbench", "匹配图层数 %1").arg(count));
  };
  QObject::connect(query, &QLineEdit::textChanged, dialog, search);
  QObject::connect(matches, &QTreeWidget::itemDoubleClicked, jump, &QPushButton::click);
  QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
  QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, [=] {
    const auto selected = matches->selectedItems();
    if (selected.size() != 1 || selected.first()->isHidden()) return;
    auto *row = selected.first();
    const auto target = row->data(0, Qt::UserRole).value<QPersistentModelIndex>();
    if (!target.isValid() || target.data(Qt::UserRole + 2).toString() != row->text(1) ||
        QDir::toNativeSeparators(target.data(Qt::UserRole).toString()) != row->text(3)) {
      dialog->reject();
      return;
    }
    dialog->accept();
    if (target.isValid()) locate(target);
  });
  // A project switch or a language change can rebuild every row.
  QObject::connect(tree->model(), &QAbstractItemModel::modelAboutToBeReset, dialog, &QDialog::reject);
  QObject::connect(tree->model(), &QAbstractItemModel::rowsAboutToBeRemoved, dialog, &QDialog::reject);
  AppLanguage::onChanged(dialog, [dialog] { dialog->reject(); });
  search({});
  dialog->open();
  query->setFocus();
}

} // namespace gsw
