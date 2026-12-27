// For the adjacent synthetic test only. Only small generated PLYs fit this probe.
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
    if (argc != 2 || !root.isValid()) return 2;
    const auto p = inspect(app.arguments().at(1));
    const QString problem = mappingError(p, p.suggested);
    if (!problem.isEmpty()) {
        std::fprintf(stderr, "%s\n", qPrintable(problem));
        return 1;
    }
    const auto r = convert(p, p.suggested, root.path());
    if (!r.stage || !r.error.isEmpty() || r.cancelled) {
        std::fprintf(stderr, "%s\n", qPrintable(r.error));
        return 1;
    }
    QFile f(r.path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > 4096) return 2;
    QJsonArray lines, cells;
    for (auto n : p.lineNumbers) lines.append(n);
    for (const auto &row : p.rows) cells.append(QJsonArray::fromStringList(row));
    QJsonObject doc{{"qt",qVersion()}, {"columns",QJsonArray::fromStringList(p.names)},
                    {"lines",lines}, {"cells",cells}, {"standard",p.standard},
                    {"meta",r.metadata}, {"ply",QString::fromLatin1(f.readAll().toHex())}};
    std::puts(QJsonDocument(doc).toJson(QJsonDocument::Compact).constData());
}
