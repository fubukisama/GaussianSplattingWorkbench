#pragma once

#include <QByteArrayView>
#include <QCoreApplication>
#include <QFile>
#include <QStringList>
#include <QtEndian>
#include <functional>

namespace gsw::ply {

// Workspace-only tools also inspect PLY headers without linking the renderer.
// Count just the scalar types understood by the binary loader. Unknown or
// variable fields contribute no bytes to this conservative lower bound.
inline int scalarBytes(const QString &name) {
  const auto type = name.toLower();
  if (type == QLatin1String("char") || type == QLatin1String("uchar") ||
      type == QLatin1String("int8") || type == QLatin1String("uint8")) return 1;
  if (type == QLatin1String("short") || type == QLatin1String("ushort") ||
      type == QLatin1String("int16") || type == QLatin1String("uint16")) return 2;
  if (type == QLatin1String("int") || type == QLatin1String("uint") ||
      type == QLatin1String("int32") || type == QLatin1String("uint32") ||
      type == QLatin1String("float") || type == QLatin1String("float32")) return 4;
  if (type == QLatin1String("double") || type == QLatin1String("float64")) return 8;
  return 0;
}

inline QString incompleteMessage() {
  return QCoreApplication::translate("Workbench", "PLY 工作副本不完整或无法读取。请放回完整文件后重试。");
}

// Check the extent of the declared records only. This runs before replacing
// a document or publishing a package, without loading a preview or its assets.
class Payload {
  struct Field { int width, countWidth; };
  struct Element {
    qint64 rows = 0, stride = 0;
    QList<Field> fields;
    bool variable = false;
  };
  QList<Element> elements;
  QString format;
  bool knownWidths = true;

  static bool asciiRow(QFile &file, const Element &element) {
    QByteArray row;
    do {
      row = file.readLine();
      if (row.isEmpty()) return false;
      row = row.simplified();
    } while (row.isEmpty());
    QByteArrayView rest(row);
    auto token = [&]() {
      const auto end = rest.indexOf(' ');
      const auto value = end < 0 ? rest : rest.first(end);
      rest = end < 0 ? QByteArrayView{} : rest.sliced(end + 1);
      return value;
    };
    for (const auto &field : element.fields) {
      const auto value = token();
      if (value.isEmpty()) return false;
      if (field.countWidth) {
        bool ok = false;
        // Match the reader's integral list lengths, including "3.0".
        const double count = value.toDouble(&ok);
        if (!ok || !(count >= 0 && count <= rest.size()) || count != qint64(count)) return false;
        for (qint64 i = 0; i < qint64(count); ++i)
          if (token().isEmpty()) return false;
      }
    }
    return true;
  }

  bool binaryRow(QFile &file, const Element &element, qint64 size) const {
    const bool big = format == QLatin1String("binary_big_endian");
    for (const auto &field : element.fields) {
      qint64 count = 1;
      if (field.countWidth) {
        uchar raw[4];
        if (file.read(reinterpret_cast<char *>(raw), field.countWidth) != field.countWidth)
          return false;
        if (field.countWidth == 1) count = raw[0];
        else if (field.countWidth == 2)
          count = big ? qFromBigEndian<quint16>(raw) : qFromLittleEndian<quint16>(raw);
        else count = big ? qFromBigEndian<quint32>(raw) : qFromLittleEndian<quint32>(raw);
      }
      const auto bytes = count * field.width; // at most UINT32_MAX * 8
      if (bytes > size - file.pos() || file.skip(bytes) != bytes) return false;
    }
    return true;
  }

public:
  void observe(const QString &line) {
    if (line.startsWith(QLatin1String("format "))) {
      format = line.simplified().section(' ', 1, 1);
    } else if (line.startsWith(QLatin1String("element "))) {
      auto &element = elements.emplaceBack();
      element.rows = line.simplified().section(' ', 2, 2).toLongLong();
    } else if (!elements.isEmpty() && line.startsWith(QLatin1String("property "))) {
      const auto parts = line.split(' ', Qt::SkipEmptyParts);
      const bool list = parts.value(1) == QLatin1String("list");
      const int width = scalarBytes(parts.value(list ? 3 : 1));
      const int prefix = list ? scalarBytes(parts.value(2)) : 0;
      auto &element = elements.last();
      if (!width || (list && (!prefix || prefix > 4))) knownWidths = false;
      element.fields.append({width, list ? qMax(1, prefix) : 0});
      element.stride += list ? prefix : width;
      element.variable |= list;
    }
  }

  bool complete(QFile &file, const std::function<void()> &poll = {}) const {
    const bool ascii = format == QLatin1String("ascii");
    if (!ascii && format != QLatin1String("binary_little_endian") &&
        format != QLatin1String("binary_big_endian")) return false;
    const auto size = file.size();
    qint64 offset = file.pos();
    if (offset > size) return false;
    for (const auto &element : elements) {
      if (element.rows <= 0 || element.fields.isEmpty()) continue;
      // Unknown extensions retain the conservative scalar lower bound.
      // Standard binary point clouds and splats need no payload reads.
      if (!ascii && (!element.variable || !knownWidths)) {
        if (element.stride && element.rows > (size - offset) / element.stride) return false;
        offset += element.rows * element.stride;
        continue;
      }
      if (file.pos() != offset && !file.seek(offset)) return false;
      for (qint64 i = 0; i < element.rows; ++i) {
        if (i && i % 16384 == 0 && poll) poll();
        if (!(ascii ? asciiRow(file, element) : binaryRow(file, element, size))) return false;
      }
      offset = file.pos();
    }
    return file.error() == QFileDevice::NoError;
  }
};

} // namespace gsw::ply
