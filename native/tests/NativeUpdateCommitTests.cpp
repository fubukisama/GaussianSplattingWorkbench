// SPDX-License-Identifier: GPL-3.0-or-later
// Real filesystem contention in a private temporary directory, no installation.
#include "NativeFirstInstallCommit.h"
#include "NativeUpdateFixtureMarker.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include <stdexcept>

namespace {
void require(bool ok, const char *why) {
  if (!ok) throw std::runtime_error(why);
}
class BlockRename {
public:
  explicit BlockRename(const QString &path) {
    handle = CreateFileW(QDir::toNativeSeparators(path).toStdWString().c_str(),
        GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    require(handle != INVALID_HANDLE_VALUE, "open contention handle");
  }
  BlockRename(const BlockRename &) = delete;
  BlockRename &operator=(const BlockRename &) = delete;
  void release() {
    if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
    handle = INVALID_HANDLE_VALUE;
  }
  ~BlockRename() { release(); }
private:
  HANDLE handle = INVALID_HANDLE_VALUE;
};

void writeSentinel(const QString &path) {
  QFile file(path);
  require(file.open(QIODevice::WriteOnly | QIODevice::NewOnly) &&
          file.write("retained") == 8 && file.flush(), "write sentinel");
}
QByteArray bytes(const QString &path) {
  QFile file(path);
  require(file.open(QIODevice::ReadOnly), "open evidence");
  return file.readAll();
}

enum class Hold { Brief, Persistent, DestinationAppears };

void directoryCommit(Hold hold) {
  QTemporaryDir root;
  require(root.isValid(), "make owned directory");
  const auto stage = root.filePath("staged");
  const auto target = root.filePath("fresh destination");
  require(QDir().mkdir(stage), "make stage");
  writeSentinel(stage + "/payload");
  BlockRename lock(stage);
  unsigned calls = 0;
  const DWORD result = gsw::firstinstall::commitFreshDirectory(
      QDir::toNativeSeparators(stage).toStdWString(), QDir::toNativeSeparators(target).toStdWString(),
      [&](unsigned attempt) {
        require(attempt == calls++, "missing validation before rename");
        if (attempt == 1 && hold != Hold::Persistent) {
          lock.release();
          if (hold == Hold::DestinationAppears) {
            require(QDir().mkdir(target), "create concurrent destination");
            writeSentinel(target + "/owner");
          }
        }
      });
  lock.release();
  require(calls > 1 && calls <= 7, "expected bounded rename contention");
  if (hold == Hold::Brief) {
    require(result == ERROR_SUCCESS && !QFile::exists(stage) &&
            bytes(target + "/payload") == "retained", "transient directory contention");
  } else {
    require(result != ERROR_SUCCESS && bytes(stage + "/payload") == "retained" &&
            !QFile::exists(target + "/payload"), "unsafe directory publication");
    if (hold == Hold::Persistent) require(!QFile::exists(target), "target unexpectedly created");
    else require(bytes(target + "/owner") == "retained", "existing folder overwritten");
  }
}

void finalMarker(bool release) {
  QTemporaryDir root;
  require(root.isValid(), "make marker directory");
  const auto path = root.filePath("phase.json");
  const QJsonObject shown{{"phase", "shown"}};
  const QJsonObject exited{{"phase", "normal_exit"}, {"exitCode", 0}};
  require(gsw::fixture::marker(path, shown), "publish shown");
  const auto initial = bytes(path);
  BlockRename lock(path);
  QJsonObject diagnostic;
  unsigned retries = 0;
  const bool ok = gsw::fixture::marker(path, exited, &diagnostic, [&](unsigned) {
    ++retries;
    require(bytes(path) == initial, "incomplete marker became visible");
    if (release) lock.release();
  });
  lock.release();
  require(retries > 0 && retries <= 6 && ok == release &&
          diagnostic.value("committed").toBool() == release, "marker retry outcome");
  require(QJsonDocument::fromJson(bytes(path)).object() == (release ? exited : shown),
          "wrong final marker");
  require(QDir(root.path()).entryList(QDir::Files | QDir::Hidden).size() == 1, "leftover marker");
}
}

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  try {
    directoryCommit(Hold::Brief);
    directoryCommit(Hold::Persistent);
    directoryCommit(Hold::DestinationAppears);
    finalMarker(true);
    finalMarker(false);
    std::puts("COMMIT_CONTENTION_PASS stage=released,held,occupied marker=released,held");
    return 0;
  } catch (const std::exception &error) {
    std::fprintf(stderr, "COMMIT_CONTENTION_FAIL: %s\n", error.what());
    return 1;
  }
}
