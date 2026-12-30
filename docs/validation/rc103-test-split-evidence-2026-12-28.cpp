// Isolated QtCore check of the shared project / training summary. No window or renderer.
#include "CameraDatasetInfo.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTranslator>
#include <cstdio>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc != 3) return 2;
    QTranslator catalog;
    if (!catalog.load(app.arguments().at(1)) || !app.installTranslator(&catalog)) return 3;
    QFile input(app.arguments().at(2));
    if (!input.open(QIODevice::ReadOnly)) return 4;
    const auto cases = QJsonDocument::fromJson(input.readAll()).array();
    if (cases.isEmpty()) return 5;
    QJsonArray result;
    for (const auto &item : cases) {
        if (!item.isObject()) return 6;
        const auto info = item.toObject();
        result.append(QJsonObject{{"text", gsw::CameraDatasetInfo::summaryText(info)},
                                  {"blocked", gsw::CameraDatasetInfo::blocked(info)},
                                  {"decision", gsw::CameraDatasetInfo::decisionText(info)}});
    }
    std::puts(QJsonDocument(result).toJson(QJsonDocument::Compact).constData());
}
