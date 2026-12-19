#pragma once

#include <QDialog>
#include <QJsonObject>
#include <QProcessEnvironment>

class QLineEdit;
class QComboBox;
class QSpinBox;
class QDoubleSpinBox;
class QCheckBox;
class QLabel;

namespace gsw {
namespace diagnostic { class Preflight; }
class MeshGenerationDialog final : public QDialog {
  Q_OBJECT
public:
  explicit MeshGenerationDialog(const QString &modelDirectory, QWidget *parent = nullptr);
  [[nodiscard]] QJsonObject configuration() const;
  void setCameraDatasetPath(const QString &path);
  void setReconstructionProbe(const QString &python,const QString &backend,const QProcessEnvironment &environment);
signals:
  void reconstructionReviewRequested();
protected:
  void accept() override;
private:
  void refreshSource();
  void scanDiagnostics();
  diagnostic::Preflight *mQualityRisk = nullptr;
  void refreshOptions();
  QLineEdit *mSource;
  QComboBox *mMode;
  QComboBox *mQuality;
  QSpinBox *mResolution;
  QSpinBox *mClusters;
  QSpinBox *mDownsample;
  QCheckBox *mTexture;
  QSpinBox *mTextureResolution;
  QLineEdit *mDataset;
  QComboBox *mCoordinateMode;
  QDoubleSpinBox *mAlpha;
  QSpinBox *mPixelStride;
  QSpinBox *mMaxPoints;
  QSpinBox *mMemoryBudget;
  QLabel *mSourceSummary;
  QLabel *mHint;
  QString mBackend;
  int mIteration = 0;
};
} // namespace gsw
