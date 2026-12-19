#pragma once
// Included inside namespace gsw by ReconstructionReviewSmokeTest.cpp.
// Only the hosted specialty sets GSW_DIAGNOSTICS_EVIDENCE.
static bool diagnosticReviewSmoke(const QString &python, const QString &backend, const QString &frames) {
  const QDir job(qEnvironmentVariable("GSW_REVIEW_JOB"));
  const QString dataset=job.filePath(QStringLiteral("diagnosis"));
  const auto environment=QProcessEnvironment::systemEnvironment();
  const QDir out(frames);
  const auto before=snapshot(dataset);
  if (!check(!before.isEmpty(),"owned diagnostic fixture")) return false;
  ReconstructionReviewDialog dialog(dataset,python,backend,environment);
  dialog.resize(1200,820);
  dialog.show();
  if (!check(wait([&]{return !dialog.busy() && dialog.report()["ready"].toBool();}),"real inspection")) return false;
  auto *quality=dialog.findChild<QCheckBox *>("reviewQuality");
  auto *layer=dialog.findChild<QComboBox *>("reviewCoverage");
  auto *region=dialog.findChild<QComboBox *>("reviewRegion");
  auto *table=dialog.findChild<QTableView *>("reviewImages");
  auto *filter=dialog.findChild<QComboBox *>("reviewFilter");
  auto *viewport=dialog.findChild<NativeViewport *>("reviewSparseViewport");
  auto *exportButton=dialog.findChild<QPushButton *>("reviewExport");
  if (!check(quality && layer && region && table && filter && viewport && exportButton,
             "MISSING_diagnostic_controls")) return false;
  if (!quality->isChecked()) quality->click();
  auto *model=table->model();
  auto select=[&](QString name) {
    for (int i=0;i<model->rowCount();++i) {
      if (model->index(i,0).data(Qt::UserRole).toJsonObject()["name"].toString()!=name) continue;
      table->setCurrentIndex(model->index(i,0));
      return i;
    }
    return -1;
  };
  const int i=select(QStringLiteral("left/frame.png"));
  auto cell=[&](int col){return model->index(i,col).data().toString();};
  if (!check(i>=0 && cell(1).toInt()==48 && cell(2).toDouble()==5 && cell(3).toDouble()==5 &&
             cell(4).toDouble()>90 && !cell(5).isEmpty(),"public columns: count, RMS, P95, focus and flag")) return false;
  const auto settle=[] {
    QEventLoop loop;QTimer::singleShot(140,&loop,&QEventLoop::quit);loop.exec();
  };
  filter->setCurrentIndex(filter->findData(QStringLiteral("flagged")));
  if (!check(model->rowCount()==3 && select("loose.png")>=0 && select("right/frame.png")>=0 &&
             select("left/frame.png")>=0,"filter flags without losing file identity")) return false;
  const QJsonValue identity=dialog.report()["identity"];
  for (const auto &lang:AppLanguage::supported()) {
    if (!AppLanguage::apply(lang,false)) return false;
    settle();
    for (int row=0;row<model->rowCount();++row) {
      const auto cell=model->index(row,5);
      if (!check(table->columnWidth(5)>=table->fontMetrics().horizontalAdvance(cell.data().toString())+8 &&
                 table->viewport()->rect().contains(table->visualRect(cell)),
                 "readable full flag at normal width"))return false;
    }
    if (!check(quality->isVisible() && model->rowCount()==3 && select("left/frame.png")>=0 &&
        dialog.report()["identity"]==identity && !dialog.busy() &&
        dialog.grab().save(out.filePath(lang+".png")),"localized values and selection"))return false;
  }
  if (!AppLanguage::apply(QStringLiteral("zh_CN"),false))return false;
  layer->setCurrentIndex(layer->findData(QStringLiteral("coverage")));
  settle();
  if (!check(layer->currentIndex()>=0 && region->count()>1 && viewport->isEnabled() &&
        wait([&]{return viewport->renderedPointCount()==48;}),"observed support appears on the actual viewport"))return false;
  const auto target=viewport->viewTarget();
  if (!viewport->grabFramebuffer().save(out.filePath("heat.png")) ||
      !dialog.grab().save(out.filePath("coverage.png")))return false;
  region->setCurrentIndex(1);
  settle();
  if (!check(viewport->viewTarget()!=target && region->currentData().toJsonObject()["count"].toInt()>1 &&
             dialog.grab().save(out.filePath("weak.png")),
             "weak region moves the isolated review pivot")) return false;
  region->setCurrentIndex(0);
  if (!check(viewport->viewTarget()==target,"overview restores the original pivot"))return false;
  const auto file=out.filePath("report.json");
  exportButton->click();
  auto *chooser=dialog.findChild<QFileDialog *>("reviewReportChooser");
  if (!check(chooser && chooser->isVisible(),"export from the real file dialog"))return false;
  chooser->setDirectory(out.absolutePath());
  chooser->selectFile(QFileInfo(file).fileName());
  static_cast<QDialog *>(chooser)->accept();
  if (!check(wait([&]{return QFileInfo(file).size()>0;}),"report saved"))return false;
  QFile saved(file);
  if (!saved.open(QIODevice::ReadOnly)) return false;
  const auto receipt=QJsonDocument::fromJson(saved.readAll()).object();
  if (!check(receipt["identity"]==identity && receipt["rows"].toArray().size()==5 &&
        receipt["diagnostics"].toObject()["risk"].toObject()["flagged"].toInt()==3 &&
        !receipt.contains("dataset") && !receipt.contains("snapshots"),
        "export uses full selection-independent record without system paths")) return false;
  if (!check(before==snapshot(dataset),"original images, tracks and training model are unchanged"))return false;
  for (const auto &id:{QStringLiteral("3dgs"),QStringLiteral("2dgs")}) {
    TrainingDialog train(dataset,QStringLiteral("owned"),dataset,true,true);
    auto *combo=train.findChild<QComboBox *>("trainingBackendCombo");
    auto *risk=train.findChild<QLabel *>("reconstructionRisk");
    if (!check(combo && risk && combo->findData(id)>=0,"training backend and diagnostic summary"))return false;
    combo->setCurrentIndex(combo->findData(id));
    train.setReconstructionProbe(python,backend,environment);
    train.show();
    if (!check(wait([&]{return risk->isVisible() && risk->text().contains("3") &&
                               risk->text().contains(QCoreApplication::translate("Workbench","高风险"));}),
               "training dialog reports the independent flagged count"))return false;
    const auto cfg=train.configurationDocument();
    auto *entry=train.findChild<QPushButton *>("trainingReconstructionReview");
    QString reviewPath;
    QObject::connect(&train,&TrainingDialog::reconstructionReviewRequested,&train,
                     [&](const QString &path,const QString &,const QString &){reviewPath=path;});
    if (!entry)return false;
    entry->click();
    if (!check(reviewPath==dataset && train.configurationDocument()==cfg && combo->currentData()==id,
               "training review preserves the selected backend and all options"))return false;
    settle();
    if (!check(train.rect().contains(QRect(risk->mapTo(&train,QPoint()),risk->size())),
               "risk visible without scrolling before starting training"))return false;
    if (!train.grab().save(out.filePath(id+"-training.png")))return false;
    train.close();
  }
  const QString modelRoot=QDir(dataset).filePath("trained");
  MeshGenerationDialog mesh(modelRoot);
  mesh.setReconstructionProbe(python,backend,environment);
  mesh.show();
  auto *meshRisk=mesh.findChild<QLabel *>("reconstructionRisk");
  if (!check(meshRisk && wait([&]{return meshRisk->text().contains(QCoreApplication::translate("Workbench","高风险")) &&
                                        meshRisk->text().contains("3");}),"mesh preflight tracks its model"))return false;
  auto *methods=mesh.findChild<QComboBox *>("meshMethodCombo");
  auto *button=mesh.findChild<QPushButton *>("meshReconstructionReview");
  if (!methods || !button) return false;
  int requests=0;
  QObject::connect(&mesh,&MeshGenerationDialog::reconstructionReviewRequested,&mesh,[&]{++requests;});
  for (int j=0;j<methods->count();++j) {
    methods->setCurrentIndex(j);
    const auto config=mesh.configuration();
    button->click();
    if (config!=mesh.configuration()) return false;
  }
  if (!check(requests==methods->count() && methods->count()>=5,"all mesh/depth entry actions preserved"))return false;
  const auto config=mesh.configuration();
  mesh.close();
  ReconstructionReviewDialog derived({},python,backend,environment);
  derived.setModelDirectory(config["modelDirectory"].toString(),config["iteration"].toInt());
  derived.resize(1200,820);derived.show();
  if (!check(wait([&]{return !derived.busy() && derived.report()["ready"].toBool();}),
             "selected mesh iteration has quality report"))return false;
  auto *modes=derived.findChild<QComboBox *>("reviewCoverage");
  if (!modes || modes->findData("surface")<0) return false;
  modes->setCurrentIndex(modes->findData("surface"));
  settle();
  const auto surface=derived.report()["diagnostics"].toObject()["surface"].toObject();
  if (!check(surface["iteration"].toInt()==3 && surface["weak"].toInt()==1 &&
             derived.grab().save(out.filePath("mesh.png")) && snapshot(dataset)==before,
             "estimated surface on the selected 3DGS iteration does not rewrite inputs"))return false;
  derived.close();
  dialog.show();
  // Exercise stale result refusal after a source was replaced.
  QFile changed(QDir(dataset).filePath("input/loose.png"));
  if (!changed.open(QIODevice::Append) || changed.write("changed")!=7)return false;
  changed.close();
  if (!check(wait([&]{return !exportButton->isEnabled() && !layer->isEnabled();}),
             "modified source invalidates result and export")) return false;
  std::fprintf(stderr,"DIAGNOSTICS_WINDOW_PASS\n");
  return true;
}
