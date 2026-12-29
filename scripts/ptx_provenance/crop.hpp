// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QFile>
#include <QJsonObject>
#include <QStringList>
#include <csignal>

namespace evidence {
struct Failure { const char *code; };
extern volatile std::sig_atomic_t interrupted;
void poll();
void require(bool, const char *);
void writeAll(QFile &, const QByteArray &);
void finish(QFile &);
void input(QFile &);
QByteArray line(const QJsonObject &);
QByteArray digest(const QString &, QFile *copy = nullptr);
void equalFiles(const QString &, const QString &, const char *);
void verifyStation(const QStringList &args);
QJsonObject cropProof(const QStringList &args);
} // namespace evidence
