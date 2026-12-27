// SPDX-License-Identifier: MIT
// Synthetic QtCore checks for the RC55 text point import path. No user inputs.
#include "TextPointImport.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <cstdio>
using namespace gsw::textpoints;

static QString digest(const QByteArray &data) {
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc != 1) return 2;
    struct Names { QString source, stem, work; };
    const Names paths[] = {
        {"source", "scan", "work"},
        {"input data", "scan 01", "work folder"},
        {"source", "测量 一号", "work"},
        {"source", "測量 データ", "work"},
        {"原始 数据/現場 点群", "scan", "work"},
        {"source", "scan", "作業 フォルダー/工作 副本"},
        {"建物 調査/原始 点云", "観測 点 甲", "測量 工程/输出 结果"}
    };
    const QByteArray csv = "z,blue,x,green,y,red\n-0.5,255,650000.125,128,42.25,0\n2,8,650000.375,10,42.75,250\n";
    const QByteArray xyz = "650000.125 42.25 -0.5 0 128 255\n650000.375 42.75 2 250 10 8\n";
    QByteArray expected;
    QDataStream data(&expected, QIODevice::WriteOnly);
    data.setByteOrder(QDataStream::LittleEndian);
    data << 650000.125 << 42.25 << -0.5 << quint8(0) << quint8(128) << quint8(255)
         << 0.0 << 128.0 << 255.0 << quint8(1)
         << 650000.375 << 42.75 << 2.0 << quint8(250) << quint8(10) << quint8(8)
         << 250.0 << 10.0 << 8.0 << quint8(1);
    if (data.status() != QDataStream::Ok || expected.size() != 104) return 3;

    QJsonArray cases;
    QByteArray baseline;
    for (const auto &names : paths) {
        QTemporaryDir tmp;
        if (!tmp.isValid()) return 4;
        const QDir dir(tmp.path());
        if (!dir.mkpath(names.source) || !dir.mkpath(names.work)) return 5;
        const auto root = dir.filePath(names.work);
        for (bool standard : {false, true}) {
            const auto name = names.stem + (standard ? ".xyz" : ".csv");
            const QString input = QDir(dir.filePath(names.source)).filePath(name);
            const auto &bytes = standard ? xyz : csv;
            QFile src(input);
            if (!src.open(QIODevice::WriteOnly | QIODevice::NewOnly) || src.write(bytes) != bytes.size()) return 6;
            src.close();
            const auto p = inspect(input);
            if (p.source != input || p.standard != standard || !mappingError(p, p.suggested).isEmpty()) return 7;
            const auto result = convert(p, p.suggested, root);
            if (!result.stage || result.cancelled || !result.error.isEmpty()) return 8;
            const auto meta = result.metadata;
            const auto columns = standard ? QJsonArray{0,1,2,3,4,5,-1} : QJsonArray{2,4,0,5,3,1,-1};
            if (meta["name"].toString() != name || meta["columnsZeroBased"].toArray() != columns ||
                meta["pointCount"].toInteger() != 2 || meta["validColorCount"].toInteger() != 2 ||
                meta["sourceSha256"].toString() != digest(bytes)) return 9;
            if (!src.open(QIODevice::ReadOnly) || src.readAll() != bytes) return 10;
            QFile out(result.path);
            if (QFileInfo(result.stage->path()).absolutePath() != root ||
                result.path != QDir(result.stage->path()).filePath("points.ply") ||
                !QFileInfo(result.path).isFile() || !out.open(QIODevice::ReadOnly)) return 11;
            const QByteArray ply = out.readAll();
            const QByteArray marker = "end_header\n";
            const auto pos = ply.indexOf(marker);
            if (!ply.startsWith("ply\nformat binary_little_endian 1.0\nelement vertex 2\n") ||
                pos < 0 || ply.mid(pos + marker.size()) != expected) return 12;
            if (baseline.isEmpty()) baseline = ply;
            if (ply != baseline) return 13;
            cases.append(QJsonObject{{"input",names.source + "/" + name}, {"root",names.work},
                                     {"sourceSha256",digest(bytes)}, {"columns",columns}});
        }
    }
    QJsonObject result{{"qt",qVersion()}, {"passed",cases.size()}, {"plySha256",digest(baseline)},
                       {"vertexDataSha256",digest(expected)}, {"cases",cases}};
    std::puts(QJsonDocument(result).toJson(QJsonDocument::Indented).constData());
}
