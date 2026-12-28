// Synthetic QA only. The Python driver supplies the edited package and a fresh output name.
#include "WorkspaceDocument.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonDocument>
#include <cstdio>

using namespace gsw;

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc != 3) return 2;
    const auto input = app.arguments()[1], output = app.arguments()[2];
    const QFileInfo dest(output);
    if (dest.exists() || dest.isSymLink() || !output.endsWith(".gsw")) return 2;
    WorkspaceDocument doc;
    QString err;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d %s\n", __LINE__, qPrintable(err)); return 3; } } while (false)
    CHECK(doc.load(input, &err) && !doc.isModified());
    const auto objects = doc.sceneObjects();
    CHECK(objects.size() == 2 && objects.last().savedDeletion.count(true) == 2);
    const auto first = objects.first(), second = objects.last();
    const auto reference = [](const WorkspaceDocument &d, const SceneObject &s) {
        return d.savedTextLayerReference(s.id, s.path, s.savedDeletion);
    };
    const auto before = reference(doc, second);
    CHECK(!before.isEmpty() && reference(doc, first).isEmpty());
    CHECK(doc.activateSceneObject(first.id) && doc.isModified());
    CHECK(reference(doc, first).isEmpty() && reference(doc, second).isEmpty());
    CHECK(doc.projectFilePath() == input && !QFileInfo::exists(output));
    CHECK(doc.save(output, &err) && !doc.isModified());
    const auto active = doc.sceneObjects().first();
    const auto after = reference(doc, active);
    CHECK(active.id == first.id && !after.isEmpty() && reference(doc, doc.sceneObjects().last()).isEmpty());
    WorkspaceDocument reopened;
    CHECK(reopened.load(output, &err) && reopened.activeSceneId() == first.id);
    const auto saved = reopened.sceneObjects();
    CHECK(saved.size() == 2 && reference(reopened, saved.first()) == after);
    CHECK(saved.last().id == second.id && saved.last().savedDeletion == second.savedDeletion);
    std::puts(QJsonDocument(QJsonObject{{"before", before}, {"after", after}}).toJson(QJsonDocument::Compact).constData());
}
