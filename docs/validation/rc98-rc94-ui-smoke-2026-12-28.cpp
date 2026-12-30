// Synthetic RC79 projects only, private offscreen clipboard. No MainWindow or GL.
#include "AppLanguage.h"
#include "ModelExportDialog.h"
#include "PlyPointCloudLoader.h"
#include "SceneEditModel.h"
#include "WorkspaceDocument.h"
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QtTest/QTest>
#include <cstdio>

using namespace gsw;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "check %d: %s\n", __LINE__, #x); return 3; } } while (false)

int main(int argc, char **argv) {
    CHECK(argc == 5 && qgetenv("QT_QPA_PLATFORM") == "offscreen" &&
          qEnvironmentVariableIsEmpty("DISPLAY") && qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY"));
    QApplication app(argc, argv);
    CHECK(QApplication::platformName() == "offscreen");
    const auto a = app.arguments();
    CHECK(AppLanguage::initialize(a[1]) && AppLanguage::current() == a[1]);
    WorkspaceDocument doc;
    QString error;
    CHECK(doc.load(a[2], &error) && !doc.isModified());
    const auto layers = doc.sceneObjects();
    CHECK(layers.size() == 2);
    const auto &layer = layers.last();
    CHECK(doc.activeSceneId() == layer.id && layer.vertexCount == 10);
    const auto cloud = PlyPointCloudLoader::load(layer.path);
    CHECK(cloud.isValid() && !cloud.hasMesh() && !cloud.hasGaussianAttributes && !cloud.hasSurfelAttributes);
    CHECK(cloud.coordinates.unitDeclared && cloud.coordinates.unit == SceneLengthUnit::Millimetres &&
          !cloud.coordinates.hasUnitConflict() && layer.textCloud.value("schema") == "gsw.text_points/1");
    SceneEditModel edits;
    edits.reset(10);
    CHECK(edits.restoreProjectDeletion(layer.savedDeletion));
    const auto reference = [&] {
        return doc.savedTextLayerReference(layer.id, layer.path, edits.deletedBits());
    };
    const auto key = reference();
    CHECK(!key.isEmpty() && key == a[3] && !edits.hasUnsavedChanges());
    CHECK(doc.savedTextLayerReference(layers.first().id, layer.path, edits.deletedBits()).isEmpty());
    CHECK(doc.savedTextLayerReference(layer.id, layers.first().path, edits.deletedBits()).isEmpty());
    ModelExportOptions model;
    model.sourcePath = layer.path;
    model.coordinates = cloud.coordinates;
    model.deletedVertices = edits.deletedBits();
    model.surveySource = layer.textCloud;
    const QStringList paths{layers.first().path, layer.path};
    ModelExportDialog dlg(model, false, false, paths, nullptr, key);
    dlg.setCollectionScopes({layer.path}, paths, true);
    dlg.setModal(true);
    dlg.resize(790, 730);
    dlg.show();
    app.processEvents();
    const auto fmt = dlg.findChild<QComboBox *>("modelExportFormat");
    const auto scope = dlg.findChild<QComboBox *>("modelExportScope");
    const auto ref = dlg.findChild<QLineEdit *>("savedTextLayerReference");
    const auto scroll = dlg.findChild<QScrollArea *>("dialogBodyScroll");
    const auto target = dlg.findChild<QLineEdit *>("modelExportPath");
    const auto submit = dlg.findChild<QPushButton *>("confirmModelExport");
    CHECK(dlg.isVisible() && fmt && scope && ref && scroll && target && submit);
    CHECK(dlg.exportScope() == "current" && fmt->currentData().toInt() == int(ModelExportFormat::Ply));
    CHECK(!ref->isVisible() && ref->isReadOnly() && ref->text() == key);
    for (auto kind : {ModelExportFormat::Xyz, ModelExportFormat::Csv}) {
        fmt->setCurrentIndex(fmt->findData(int(kind)));
        app.processEvents();
        CHECK(fmt->currentIndex() >= 0 && ref->isVisible() && ref->text() == key);
    }
    for (const auto &mode : {"selected", "visible", "current"}) {
        scope->setCurrentIndex(scope->findData(mode));
        app.processEvents();
        CHECK(dlg.exportScope() == mode && ref->isVisible() == (dlg.exportScope() == "current"));
    }
    const auto copy = qobject_cast<QPushButton *>(ref->focusProxy());
    CHECK(copy && copy->isVisible() && copy->isEnabled() && !copy->text().isEmpty());
    CHECK(!ref->accessibleName().isEmpty() && !dlg.windowTitle().isEmpty());
    scroll->ensureWidgetVisible(copy);
    app.processEvents();
    const auto out = target->text();
    CHECK(!out.isEmpty() && !QFileInfo::exists(out));
    int submits = 0;
    QObject::connect(submit, &QPushButton::clicked, [&]{ ++submits; });
    auto *clip = QApplication::clipboard();
    CHECK(clip);
    for (bool keyboard : {false, true}) {
        clip->setText("synthetic-before");
        CHECK(clip->text() == "synthetic-before");
        if (keyboard) {
            ref->setFocus();
            app.processEvents();
            CHECK(app.focusWidget() == copy);
            QTest::keyClick(copy, Qt::Key_Return);
        } else {
            QTest::mouseClick(copy, Qt::LeftButton);
        }
        app.processEvents();
        CHECK(clip->text() == key && ref->selectedText() == key);
        CHECK(dlg.isVisible() && submits == 0 && target->text() == out && !QFileInfo::exists(out));
    }
    // Capture only the actual saved-layer panel, without source or target paths.
    if (a[4] != "-") {
        CHECK(!QFileInfo::exists(a[4]) && ref->parentWidget()->grab().save(a[4], "PNG"));
    }
    QTest::keyClick(&dlg, Qt::Key_Escape);
    app.processEvents();
    CHECK(!dlg.isVisible() && dlg.result() == QDialog::Rejected && submits == 0 && !QFileInfo::exists(out));
    CHECK(!doc.isModified() && reference() == key);
    const auto deleted = edits.deletedCount();
    edits.applySelection({3}, SelectionOperation::Replace);
    CHECK(edits.deleteSelection() == 1 && edits.hasUnsavedChanges() && reference().isEmpty());
    model.deletedVertices = edits.deletedBits();
    ModelExportDialog dirty(model, false, false, paths, nullptr, reference());
    CHECK(!dirty.findChild<QLineEdit *>("savedTextLayerReference"));
    edits.discardProjectChanges();
    CHECK(reference() == key);
    CHECK(doc.setSceneObjectVisibility({layers.first().id}, !layers.first().visible));
    CHECK(doc.isModified() && reference().isEmpty());
    const QJsonObject result{{"language", a[1]}, {"title", dlg.windowTitle()},
        {"label", ref->accessibleName()}, {"copy", copy->text()}, {"copied", clip->text()},
        {"deleted", deleted}, {"submitClicks", submits}};
    std::puts(QJsonDocument(result).toJson(QJsonDocument::Compact).constData());
}
