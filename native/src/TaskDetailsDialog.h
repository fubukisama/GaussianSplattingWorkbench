#pragma once

#include <QDialog>
#include <QSharedPointer>

class QCheckBox;
class QAction;
class QBoxLayout;
class QEvent;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QResizeEvent;
class QScrollArea;
class QToolButton;

namespace gsw {
class TaskRecord;

class TaskDetailsDialog final : public QDialog {
  Q_OBJECT
public:
  explicit TaskDetailsDialog(const QSharedPointer<TaskRecord> &record, QWidget *parent = nullptr);

protected:
  bool eventFilter(QObject *watched, QEvent *event) override;
  void resizeEvent(QResizeEvent *event) override;
  void changeEvent(QEvent *event) override;

private:
  void refreshLayout();
  void refreshIcons();
  void refreshSummary();
  void showFind();
  void closeFind();
  void findInLog(bool backwards);
  void appendRetainedLog(const QString &appendedText, qsizetype removedCharacters);
  void openOutputDirectory();
  void copySummary();
  void exportRetainedLog();
  void setStatus(const char *source, const QString &argument = {});

  QSharedPointer<TaskRecord> mRecord;
  QLabel *mName = nullptr;
  QLabel *mState = nullptr;
  QLabel *mStarted = nullptr;
  QLabel *mFinished = nullptr;
  QLabel *mOutput = nullptr;
  QLabel *mTruncation = nullptr;
  QLabel *mStatus = nullptr;
  QPlainTextEdit *mLogs = nullptr;
  QWidget *mFindBar = nullptr;
  QLineEdit *mFindInput = nullptr;
  QLabel *mFindMiss = nullptr;
  QToolButton *mFindClose = nullptr;
  QCheckBox *mFollow = nullptr;
  QAction *mOpenOutput = nullptr;
  QAction *mCopySummary = nullptr;
  QAction *mExportLog = nullptr;
  QAction *mFindLog = nullptr;
  QScrollArea *mSummaryScroll = nullptr;
  QBoxLayout *mLogActions = nullptr;
  QString mRenderedRawLog;
  const char *mStatusSource = nullptr;
  QString mStatusArgument;
};
} // namespace gsw
