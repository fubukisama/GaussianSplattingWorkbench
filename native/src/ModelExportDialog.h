#pragma once
#include "ModelExport.h"
#include <QDialog>

class QComboBox;
class QCheckBox;
class QLineEdit;
class QLabel;
class QListWidget;

namespace gsw {
class ModelExportDialog final : public QDialog {
  Q_OBJECT
public:
  ModelExportDialog(const ModelExportOptions &source, bool mesh, bool gaussian,
                    const QStringList &protectedPaths, QWidget *parent = nullptr,
                    const QString &savedTextLayer = {});
  [[nodiscard]] ModelExportOptions options() const;
  void setCollectionScopes(const QStringList &selectedSources,const QStringList &visibleSources,bool currentReady);
  [[nodiscard]] QString exportScope() const;
  [[nodiscard]] QString collectionDirectory() const;
  [[nodiscard]] ModelExportFormat collectionFormat() const;
private:
  void refreshDescription();
  void refreshCollection();
  void chooseFile();
  void confirmExport();
  ModelExportOptions mSource;
  bool mGaussian;
  QStringList mProtectedPaths;
  QComboBox *mFormat;
  QComboBox *mCoordinates;
  QCheckBox *mBakeSceneTransform;
  QComboBox *mOutputUnit;
  CameraScaleRecoveryCapability mRecovery;
  QLabel *mCoordinateInfo;
  QWidget *mSpzOptions;
  QComboBox *mSpzVersion;
  QComboBox *mSpzQuality;
  QComboBox *mSpzShDegree;
  QLineEdit *mPath;
  QLabel *mDescription;
  QWidget *mSavedTextLayer = nullptr;
  QWidget *mScopePane;
  QWidget *mSinglePane;
  QWidget *mCollectionPane;
  QLabel *mCollectionCount;
  QLabel *mCollectionDescription;
  QComboBox *mCollectionFormat;
  QListWidget *mCollectionNames;
  QComboBox *mScope;
  QLineEdit *mCollectionDirectory;
  QStringList mSelectedSources,mVisibleSources;
};
} // namespace gsw
