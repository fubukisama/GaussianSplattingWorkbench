#include "SceneEditModel.h"

#include <algorithm>

namespace gsw {

void SceneEditModel::reset(const qsizetype pointCount) {
  mSelected = QBitArray(std::max<qsizetype>(0, pointCount), false);
  mDeleted = QBitArray(std::max<qsizetype>(0, pointCount), false);
  mProjectDeleted = mDeleted;
  mSelectedCount = 0;
  mDeletedCount = 0;
  mUndoStack.clear();
  mRedoStack.clear();
  mRevision = 0;
  mExportedRevision = 0;
}

void SceneEditModel::applySelection(const QVector<quint32> &indices,
                                    const SelectionOperation operation) {
  if (operation == SelectionOperation::Replace) {
    clearSelection();
  }

  const bool selected = operation != SelectionOperation::Subtract;
  for (const quint32 sourceIndex : indices) {
    const qsizetype index = static_cast<qsizetype>(sourceIndex);
    if (index < 0 || index >= mSelected.size() || mDeleted.testBit(index)) {
      continue;
    }
    setSelected(index, selected);
  }
}

void SceneEditModel::clearSelection() {
  mSelected.fill(false);
  mSelectedCount = 0;
}

void SceneEditModel::invertSelection() {
  for (qsizetype index = 0; index < mSelected.size(); ++index) {
    setSelected(index, !mDeleted.testBit(index) && !mSelected.testBit(index));
  }
}

qsizetype SceneEditModel::deleteSelection(Deletion *capture) {
  if (capture) *capture = {};
  if (mSelectedCount == 0) {
    return 0;
  }

  Deletion command;
  command.indices.reserve(mSelectedCount);
  for (qsizetype index = 0; index < mSelected.size(); ++index) {
    if (!mSelected.testBit(index) || mDeleted.testBit(index)) {
      continue;
    }
    command.indices.append(static_cast<quint32>(index));
    setSelected(index, false);
    setDeleted(index, true);
  }

  if (command.indices.isEmpty()) {
    return 0;
  }
  const qsizetype deleted = command.mCount = command.indices.size();
  recordDeletion(std::move(command), capture);
  ++mRevision;
  return deleted;
}

void SceneEditModel::recordDeletion(Deletion command, Deletion *capture) {
  if (capture) {
    *capture = std::move(command);
    return;
  }
  if (mUndoStack.size() >= MaximumHistoryEntries) {
    mUndoStack.removeFirst();
  }
  mUndoStack.append(std::move(command));
  mRedoStack.clear();
}

void SceneEditModel::replayDeletion(const Deletion &command, const bool deleted) {
  const auto apply = [&](qsizetype i) {
    setDeleted(i, deleted);
    setSelected(i, !deleted);
  };
  if (command.fromProject()) {
    for (qsizetype i = 0; i < mDeleted.size(); ++i) {
      if (command.restoredProjectMask.testBit(i)) apply(i);
    }
  } else {
    for (const auto index : command.indices) apply(index);
  }
  ++mRevision;
}

qsizetype SceneEditModel::undo() {
  if (mUndoStack.isEmpty()) return 0;
  auto command = mUndoStack.takeLast();
  replayDeletion(command, false);
  mRedoStack.append(std::move(command));
  return mRedoStack.last().count();
}

qsizetype SceneEditModel::redo() {
  if (mRedoStack.isEmpty()) return 0;
  auto command = mRedoStack.takeLast();
  replayDeletion(command, true);
  mUndoStack.append(std::move(command));
  return mUndoStack.last().count();
}

void SceneEditModel::markExported() { mExportedRevision = mRevision; }

bool SceneEditModel::restoreProjectDeletion(const QBitArray &saved, Deletion *capture) {
  if (capture) *capture = {};
  if (!saved.isEmpty() && saved.size() != pointCount()) return false;
  if (saved.isEmpty() ? mDeletedCount == 0 : saved == mDeleted) {
    mProjectDeleted = mDeleted;
    mExportedRevision = mRevision;
    return true;
  }
  reset(pointCount());
  if (!saved.isEmpty()) {
    mDeleted = saved;
    mProjectDeleted = saved;
    mDeletedCount = saved.count(true);
    if (mDeletedCount) {
      Deletion command;
      command.restoredProjectMask = saved;
      command.mCount = mDeletedCount;
      recordDeletion(std::move(command), capture);
    }
  }
  return true;
}

void SceneEditModel::discardProjectChanges(Deletion *capture) {
  const auto saved = mProjectDeleted;
  reset(pointCount());
  (void)restoreProjectDeletion(saved, capture);
}

qsizetype SceneEditModel::pointCount() const { return mSelected.size(); }

qsizetype SceneEditModel::selectedCount() const { return mSelectedCount; }

qsizetype SceneEditModel::deletedCount() const { return mDeletedCount; }

bool SceneEditModel::canUndo() const { return !mUndoStack.isEmpty(); }

bool SceneEditModel::canRedo() const { return !mRedoStack.isEmpty(); }

bool SceneEditModel::hasUnsavedChanges() const {
  return mRevision != mExportedRevision && mDeleted != mProjectDeleted;
}

const QBitArray &SceneEditModel::selectedBits() const { return mSelected; }

const QBitArray &SceneEditModel::deletedBits() const { return mDeleted; }

void SceneEditModel::setSelected(const qsizetype index, const bool selected) {
  const bool current = mSelected.testBit(index);
  if (current == selected) {
    return;
  }
  mSelected.setBit(index, selected);
  mSelectedCount += selected ? 1 : -1;
}

void SceneEditModel::setDeleted(const qsizetype index, const bool deleted) {
  const bool current = mDeleted.testBit(index);
  if (current == deleted) {
    return;
  }
  mDeleted.setBit(index, deleted);
  mDeletedCount += deleted ? 1 : -1;
}

} // namespace gsw
