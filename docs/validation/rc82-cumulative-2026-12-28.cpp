// SPDX-License-Identifier: MIT
// A normal edit to a synthetic source at the transition between the two passes.
#include "TextPointImport.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtEndian>
#include <bit>
#include <cstdio>

int main(int argc, char **argv) {
    using namespace gsw::textpoints;
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    if (!dir.isValid()) return 1;
    const auto path = QDir(dir.path()).filePath("input.csv");
    QByteArray expected = "X[mm],Y[mm],Z[mm]\n";
    expected += QByteArray("1,2,3\n").repeated(2048);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly) || f.write(expected) != expected.size()
        || !f.flush()) return 2;
    f.close();
    const auto p = inspect(path);
    if (!p.error.isEmpty() || p.prefixBytes >= expected.size() - 6) return 3;
    bool edited = false;
    const auto interrupted = convert(p, p.suggested, dir.path(), [&](int pc) {
        if (pc != 50 || edited) return true;
        if (!f.open(QIODevice::ReadWrite) || !f.seek(expected.size() - 6)
            || f.write("7", 1) != 1 || !f.flush()) return false;
        f.close();
        expected[expected.size() - 6] = '7';
        edited = true;
        return true;
    });
    if (!edited || interrupted.cancelled || interrupted.stage || !interrupted.path.isEmpty()
        || !interrupted.metadata.isEmpty() || interrupted.error != QCoreApplication::translate(
            "Workbench", "预览后或导入期间源文件发生变化，请重新打开。")) return 4;
    if (QDir(dir.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot)
        != QStringList{"input.csv"} || !f.open(QIODevice::ReadOnly) || f.readAll() != expected) return 5;
    f.close();
    const auto fresh = inspect(path);
    const auto retry = convert(fresh, fresh.suggested, dir.path());
    const auto digest = QCryptographicHash::hash(expected, QCryptographicHash::Sha256).toHex();
    if (!retry.stage || retry.metadata["pointCount"].toInteger() != 2048 ||
        retry.metadata["sourceSha256"].toString().toLatin1() != digest) return 6;
    QFile ply(retry.path);
    if (!ply.open(QIODevice::ReadOnly) || !ply.seek(ply.size() - 24)) return 7;
    const auto x = ply.read(8);
    if (x.size() != 8 || std::bit_cast<double>(qFromLittleEndian<quint64>(x.constData())) != 7.) return 8;
    if (!f.open(QIODevice::ReadOnly) || f.readAll() != expected) return 9;
    std::puts("TEXT_SOURCE_EDIT_AND_RETRY_PASS");
}
