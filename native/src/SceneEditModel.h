#pragma once

#include <QBitArray>
#include <QVector>

namespace gsw {

enum class SelectionOperation {
  Replace,
  Add,
  Subtract,
};

class SceneEditModel final {
public:
  // A viewport transfers each delta into the shared timeline. Standalone
  // consumers may still use the model's local undo/redo API.
  class Deletion {
  public:
    [[nodiscard]] qsizetype count() const { return mCount; }
    [[nodiscard]] bool fromProject() const { return !restoredProjectMask.isEmpty(); }
  private:
    friend class SceneEditModel;
    QVector<quint32> indices;
    QBitArray restoredProjectMask;
    qsizetype mCount = 0;
  };

  void reset(qsizetype pointCount);
  void applySelection(const QVector<quint32> &indices, SelectionOperation operation);
  void clearSelection();
  void invertSelection();

  [[nodiscard]] qsizetype deleteSelection(Deletion *capture = nullptr);
  [[nodiscard]] qsizetype undo();
  [[nodiscard]] qsizetype redo();

  void markExported();
  // Saved deletion state is independent of export or transient selection.
  // Reopening restores the entire saved crop as one reversible operation.
  [[nodiscard]] bool restoreProjectDeletion(const QBitArray &saved, Deletion *capture = nullptr);
  void discardProjectChanges(Deletion *capture = nullptr);

  [[nodiscard]] qsizetype pointCount() const;
  [[nodiscard]] qsizetype selectedCount() const;
  [[nodiscard]] qsizetype deletedCount() const;
  [[nodiscard]] bool canUndo() const;
  [[nodiscard]] bool canRedo() const;
  [[nodiscard]] bool hasUnsavedChanges() const;
  [[nodiscard]] const QBitArray &selectedBits() const;
  [[nodiscard]] const QBitArray &deletedBits() const;

private:
  friend class NativeViewport;
  void replayDeletion(const Deletion &command, bool deleted);
  void recordDeletion(Deletion command, Deletion *capture);
  static constexpr qsizetype MaximumHistoryEntries = 32;

  void setSelected(qsizetype index, bool selected);
  void setDeleted(qsizetype index, bool deleted);

  QBitArray mSelected;
  QBitArray mDeleted;
  QBitArray mProjectDeleted;
  qsizetype mSelectedCount = 0;
  qsizetype mDeletedCount = 0;
  QVector<Deletion> mUndoStack;
  QVector<Deletion> mRedoStack;
  quint64 mRevision = 0;
  quint64 mExportedRevision = 0;
};

} // namespace gsw
