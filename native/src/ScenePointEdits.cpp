#include "ScenePointEdits.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QtEndian>
#include <utility>

namespace gsw::pointEdits {
namespace {
constexpr auto magic = "GSWEDIT1";
constexpr qsizetype magicSize = 8;
constexpr qsizetype digestSize = 32;
constexpr qsizetype prefixSize = magicSize + sizeof(quint64) + digestSize;
// A resident editable model is currently limited to 10 million points. Bound
// untrusted allocations independently instead of accepting an archive count.
constexpr qsizetype maximumMaskBytes = 16 * 1024 * 1024;

QString sha256(const QByteArray &bytes) {
  return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

bool fail(const QString &source, QString *error) {
  if (error) *error = QCoreApplication::translate(
      "Workbench", "无法核对模型的删点记录：%1").arg(QDir::toNativeSeparators(source));
  return false;
}

// Only resolve the fixed, project-owned directory. Neither a working copy
// nor an imported manifest can choose a symlink/reparse destination.
QString ownedDirectory(const QString &root, bool create) {
  const QFileInfo rootInfo(root);
  if (!rootInfo.isDir() || rootInfo.isSymLink() || rootInfo.isJunction()) return {};
  const QString canonical = rootInfo.canonicalFilePath();
  if (canonical.isEmpty()) return {};
  QDir parent(canonical);
  for (const auto &part : {QStringLiteral(".gsw"), QStringLiteral("point-edits")}) {
    QFileInfo item(parent.filePath(part));
    if (item.isSymLink() || item.isJunction()) return {};
    if (!item.exists()) {
      if (!create || !parent.mkdir(part)) return {};
      item.refresh();
    }
    if (!item.isDir() || item.isSymLink() || item.isJunction() ||
        item.canonicalFilePath() != QDir::cleanPath(parent.filePath(part))) return {};
    parent.setPath(item.canonicalFilePath());
  }
  return parent.absolutePath();
}

QByteArray sourceDigest(const QString &path, qint64 expectedSize = -1, qint64 expectedModified = -1) {
  QFileInfo before(path);
  if (!before.isFile() || before.isSymLink() || before.isJunction() ||
      (expectedSize >= 0 && before.size() != expectedSize) ||
      (expectedModified >= 0 && before.lastModified().toMSecsSinceEpoch() != expectedModified)) return {};
  QFile file(path);
  QCryptographicHash digest(QCryptographicHash::Sha256);
  if (!file.open(QIODevice::ReadOnly) || !digest.addData(&file) ||
      file.error() != QFileDevice::NoError || file.pos() != before.size()) return {};
  const QFileInfo after(path);
  if (!after.isFile() || after.size() != before.size() ||
      after.lastModified() != before.lastModified() || after.isSymLink() || after.isJunction()) return {};
  return digest.result();
}

QByteArray readRecord(const QString &path) {
  const QFileInfo info(path);
  if (!info.isFile() || info.isSymLink() || info.isJunction() ||
      info.size() <= prefixSize || info.size() > prefixSize + maximumMaskBytes) return {};
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) return {};
  const auto bytes = file.read(info.size() + 1);
  return bytes.size() == info.size() && file.atEnd() && file.error() == QFileDevice::NoError
      ? bytes : QByteArray();
}
} // namespace

bool isKey(const QString &key) {
  static const QRegularExpression pattern(QStringLiteral("\\A[0-9a-f]{64}\\z"));
  return key.size() == 64 && pattern.match(key).hasMatch();
}

QString relativeFile(const QString &key) {
  return isKey(key) ? QStringLiteral(".gsw/point-edits/") + key + QStringLiteral(".bin") : QString();
}

bool write(const QString &root, const ScenePointEditSnapshot &snapshot,
           QString *key, QString *error) {
  const auto &mask = snapshot.deleted;
  if (!key || mask.size() <= 0 || mask.size() > maximumMaskBytes * 8 ||
      snapshot.sourceSize < 0 || snapshot.sourceModified < 0) return fail(snapshot.source, error);
  if (mask.count(true) == 0) {
    key->clear();
    return true;
  }
  const auto digest = sourceDigest(snapshot.source, snapshot.sourceSize, snapshot.sourceModified);
  if (digest.size() != digestSize) return fail(snapshot.source, error);
  QByteArray bytes(magic, magicSize);
  const auto points = qToLittleEndian<quint64>(mask.size());
  bytes.append(reinterpret_cast<const char *>(&points), sizeof(points));
  bytes.append(digest);
  bytes.append(mask.bits(), (mask.size() + 7) / 8);
  const auto record = sha256(bytes);
  const auto directory = ownedDirectory(root, true);
  if (directory.isEmpty()) return fail(snapshot.source, error);
  const auto path = QDir(directory).filePath(record + QStringLiteral(".bin"));
  const QFileInfo target(path);
  if (target.isSymLink() || target.isJunction()) return fail(snapshot.source, error);
  if (target.exists()) {
    if (readRecord(path) != bytes) return fail(snapshot.source, error);
  } else {
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
      return fail(snapshot.source, error);
  }
  *key = record;
  return true;
}

static QByteArray checkedRecord(const QString &root,const QString &key,qint64 vertexCount) {
  if (!isKey(key) || vertexCount <= 0 || vertexCount > maximumMaskBytes * 8) return {};
  const auto directory = ownedDirectory(root, false);
  if (directory.isEmpty()) return {};
  const auto bytes = readRecord(QDir(directory).filePath(key + QStringLiteral(".bin")));
  if (bytes.size() != prefixSize + (vertexCount + 7) / 8 || !bytes.startsWith(magic) ||
      qFromLittleEndian<quint64>(bytes.constData() + magicSize) != quint64(vertexCount) ||
      sha256(bytes) != key) return {};
  return bytes;
}
QString boundSourceSha256(const QString &root,const QString &key,qint64 vertexCount) {
  const auto bytes=checkedRecord(root,key,vertexCount);
  return bytes.isEmpty()?QString{}:QString::fromLatin1(bytes.mid(magicSize+sizeof(quint64),digestSize).toHex());
}
bool read(const QString &root, const QString &key, const QString &source,
          const qint64 vertexCount, QBitArray *deleted, QString *error) {
  const auto bytes=checkedRecord(root,key,vertexCount);
  if(!deleted||bytes.isEmpty())return fail(source,error);
  const auto digest = sourceDigest(source);
  if (digest.size() != digestSize || bytes.mid(magicSize + sizeof(quint64), digestSize) != digest)
    return fail(source, error);
  auto bits = QBitArray::fromBits(bytes.constData() + prefixSize, vertexCount);
  if (bits.count(true) <= 0) return fail(source, error);
  *deleted = std::move(bits);
  return true;
}
} // namespace gsw::pointEdits
