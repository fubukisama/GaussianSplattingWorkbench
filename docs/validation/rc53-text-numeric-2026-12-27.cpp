// Small, synthetic files from the adjacent script only.
#include "TextPointImport.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <cstdio>
using namespace gsw::textpoints;

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir root;
    if (argc != 3 || !root.isValid()) return 2;
    const auto args = app.arguments();
    const bool manual = args[2] == "manual";
    if (!manual && args[2] != "named") return 2;
    const auto p = inspect(args[1], manual ? Options{Delimiter::Space,Header::None,0} : Options{});
    auto mapping = p.suggested;
    if (manual) mapping.col = {1,3,2,-1,-1,-1,0}; // I X Z Y
    const auto problem = mappingError(p, mapping);
    const auto r = convert(p, mapping, root.path());
    QJsonArray lines, cells;
    for (const auto line : p.lineNumbers) lines.append(line);
    for (const auto &row : p.rows) cells.append(QJsonArray::fromStringList(row));
    QJsonObject doc{{"qt",qVersion()}, {"lines",lines}, {"cells",cells},
        {"inspectError",p.error}, {"mappingError",problem}, {"convertError",r.error},
        {"stage",bool(r.stage)}, {"hasPath",!r.path.isEmpty()}, {"cancelled",r.cancelled},
        {"meta",r.metadata}};
    if (r.stage) {
        QFile f(r.path);
        if (!f.open(QIODevice::ReadOnly) || f.size() > 4096) return 2;
        doc.insert("ply",QString::fromLatin1(f.readAll().toHex()));
    }
    // Exit 0 reports a completed observation. The script checks import status.
    std::puts(QJsonDocument(doc).toJson(QJsonDocument::Compact).constData());
}
