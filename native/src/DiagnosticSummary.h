#pragma once
#include "AppLanguage.h"
#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QProcess>
#include <QShowEvent>
#include <QTimer>

// Both generation dialogs use this advisory read-only scan. It is never
// consulted by admission, the optimizer, the mesh configuration or resume.
namespace gsw::diagnostic {
inline QString trReview(const char *s) { return QCoreApplication::translate("Workbench",s); }

inline QString describe(const QString &code) {
  if (code==QLatin1String("reprojection")) return trReview(AppLanguage::source("重投影偏大"));
  if (code==QLatin1String("few_matches")) return trReview(AppLanguage::source("匹配偏少"));
  if (code==QLatin1String("soft")) return trReview(AppLanguage::source("可能失焦"));
  if (code==QLatin1String("low_texture")) return trReview(AppLanguage::source("纹理不足"));
  if (code==QLatin1String("decode_failed")) return trReview(AppLanguage::source("无法解码"));
  if (code==QLatin1String("image_budget")) return trReview(AppLanguage::source("图像超限"));
  if (code==QLatin1String("too_small")) return trReview(AppLanguage::source("图像太小"));
  if (code==QLatin1String("source_changed")) return trReview(AppLanguage::source("来源已变化"));
  if (code==QLatin1String("invalid_links")) return trReview(AppLanguage::source("异常观测"));
  if (code==QLatin1String("no_tracks")) return trReview(AppLanguage::source("无有效轨迹"));
  if (code==QLatin1String("unsupported_projection")) return trReview(AppLanguage::source("不支持此投影"));
  if (code==QLatin1String("invalid_observations")) return trReview(AppLanguage::source("观测无效"));
  if (code==QLatin1String("observation_budget")) return trReview(AppLanguage::source("观测超限"));
  if (code==QLatin1String("visibility_budget")) return trReview(AppLanguage::source("可见度预算不足"));
  if (code==QLatin1String("missing")) return trReview(AppLanguage::source("缺原图"));
  if (code==QLatin1String("conflict")) return trReview(AppLanguage::source("照片身份冲突"));
  if (code==QLatin1String("unregistered")) return trReview(AppLanguage::source("未注册"));
  if (code==QLatin1String("admission")) return trReview(AppLanguage::source("未通过重建准入检查"));
  if (code==QLatin1String("unknown_input")) return trReview(AppLanguage::source("训练输入未核实"));
  if (code==QLatin1String("known_poses")) return trReview(AppLanguage::source("已知位姿，无 SfM 误差"));
  if (code==QLatin1String("no_solution")) return trReview(AppLanguage::source("尚无重建结果"));
  if (code==QLatin1String("other_group")) return trReview(AppLanguage::source("非当前训练分组"));
  if (code==QLatin1String("weak_coverage")) return trReview(AppLanguage::source("局部视角不足"));
  if (code==QLatin1String("unverified_frame")) return trReview(AppLanguage::source("无法核实模型坐标系"));
  if (code==QLatin1String("missing_cameras")) return trReview(AppLanguage::source("用于估算的相机不全"));
  if (code==QLatin1String("model_unavailable")) return trReview(AppLanguage::source("所选迭代无法估算可见度"));
  if (code==QLatin1String("check_focus")) return trReview(AppLanguage::source("放大检查清晰度，必要时重新对焦补拍。"));
  if (code==QLatin1String("check_alignment")) return trReview(AppLanguage::source("核对相机标定、匹配和未注册照片。"));
  if (code==QLatin1String("more_angles")) return trReview(AppLanguage::source("从低覆盖区两侧补拍斜视照片，与已有照片保持重叠。"));
  if (code==QLatin1String("check_source")) return trReview(AppLanguage::source("核对源文件、训练分组及模型来源。"));
  if (code==QLatin1String("verify_tracks")) return trReview(AppLanguage::source("检查稀疏观测；只有位姿时不推算误差。"));
  if (code==QLatin1String("check_limits")) return trReview(AppLanguage::source("核对图像尺寸和诊断预算。"));
  return code;
}

inline QStringList descriptions(const QJsonValue &array) {
  QStringList lines;
  for (const auto &entry : array.toArray()) lines.append(describe(entry.toString()));
  return lines;
}

inline QString brief(const QJsonObject &risk) {
  const QString level=risk.value("severity").toString();
  if (level.isEmpty()) return trReview(AppLanguage::source("诊断未完成，请打开重建质检复核。"));
  const auto label=level=="high" ? AppLanguage::source("高风险") :
      level=="review" ? AppLanguage::source("建议复核") :
      level=="nominal" ? AppLanguage::source("未发现明显风险") : AppLanguage::source("证据不足");
  return trReview(AppLanguage::source("质检：%1 · 需检查 %2 张"))
      .arg(trReview(label)).arg(risk.value("flagged").toInt());
}

class Preflight final : public QLabel {
public:
  explicit Preflight(QWidget *parent): QLabel(parent) {
    setObjectName(QStringLiteral("reconstructionRisk"));
    setTextFormat(Qt::PlainText);
    setWordWrap(true);
    setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    setTextInteractionFlags(Qt::TextSelectableByMouse);
    mDelay.setSingleShot(true);
    connect(&mDelay,&QTimer::timeout,this,[this]{ launch(); });
    AppLanguage::onChanged(this,[this]{ refresh(); });
    hide();
  }

  void configure(const QString &python, const QString &backend, const QProcessEnvironment &env) {
    mPython=python;
    mBackend=backend;
    mEnv=env;
  }

  void inspect(const QString &dataset, const QString &camera, const QString &identity,
               const QString &model={}, int iteration=0) {
    if(mPython.isEmpty()) return;
    QStringList args{QStringLiteral("-B"),QDir(mBackend).filePath("native/worker/reconstruction_review.py"),
                     QStringLiteral("--dataset"),dataset,QStringLiteral("--backend-root"),mBackend,
                     QStringLiteral("--diagnostics"),QStringLiteral("--summary-only")};
    if (!camera.isEmpty()) args<<"--camera-dataset"<<camera;
    if (!identity.isEmpty()) args<<"--expected-identity"<<identity;
    if (!model.isEmpty()) args<<"--model-directory"<<model;
    if (iteration>0) args<<"--iteration"<<QString::number(iteration);
    if (args==mArgs && !mRisk.isEmpty()) return;
    stop();
    mArgs=args;
    mRisk={};
    if (dataset.isEmpty() && (model.isEmpty() || iteration<=0)) { hide(); return; }
    mPending=true;
    refresh();
    show();
    mDelay.start(350);
  }

  ~Preflight() override {stop();}

private:
  void stop() {
    mDelay.stop();
    mPending=false;
    if (!mReader) return;
    mReader->disconnect(this);
    if (mReader->state()!=QProcess::NotRunning) mReader->kill();
    mReader->deleteLater();
    mReader=nullptr;
  }
  void refresh() {
    const QStringList tips=descriptions(mRisk.value("actions"));
    setText(mPending ? trReview(AppLanguage::source("正在检查照片与覆盖情况…")) :
            brief(mRisk)+(tips.isEmpty() ? QString() : QStringLiteral(" · ")+tips.first()));
    setToolTip(tips.join(QLatin1Char('\n')));
  }
  void showEvent(QShowEvent *e) override {
    QLabel::showEvent(e);
    if (mPending && !mReader) mDelay.start(350);
  }
  void hideEvent(QHideEvent *e) override {
    const bool resume=mPending;
    stop();
    mPending=resume;
    QLabel::hideEvent(e);
  }
  void launch() {
    if (!mPending || mReader || !isVisible()) return;
    auto *p=new QProcess(this);
    mReader=p;
    p->setWorkingDirectory(mBackend);
    p->setProcessEnvironment(mEnv);
    connect(p,&QProcess::readyReadStandardError,this,[p]{p->readAllStandardError();});
    connect(p,&QProcess::readyReadStandardOutput,this,[this,p]{
      if (p->bytesAvailable()>128*1024) {stop(); refresh();}
    });
    connect(p,&QProcess::errorOccurred,this,[this,p](QProcess::ProcessError e){
      if (p==mReader && e==QProcess::FailedToStart) {stop(); refresh();}
    });
    connect(p,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,
            [this,p](int code,QProcess::ExitStatus status) {
      if (p!=mReader) return;
      const auto doc=QJsonDocument::fromJson(p->readAllStandardOutput()).object();
      if (code==0 && status==QProcess::NormalExit && doc["ready"].toBool() &&
          doc["schema"].toString()=="gsw.reconstruction_risk/1") mRisk=doc["risk"].toObject();
      stop();
      refresh();
    });
    QTimer::singleShot(180000,p,[this,p]{if (mReader==p) {stop(); refresh();}});
    p->start(mPython,mArgs);
  }
  QTimer mDelay;
  QProcess *mReader=nullptr;
  QString mPython,mBackend;
  QProcessEnvironment mEnv;
  QStringList mArgs;
  QJsonObject mRisk;
  bool mPending=false;
};
} // namespace gsw::diagnostic
