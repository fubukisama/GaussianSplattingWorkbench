#pragma once
#include "../third_party/cloudcompare-ascii/AsciiColumns.h"
#include <QJsonObject>
#include <QTemporaryDir>
#include <algorithm>
#include <array>
#include <functional>
#include <memory>

namespace gsw::textpoints {
using cc_ascii::Delimiter;
enum class Header { Auto, First, None };
enum class ColorScale { Byte, Unit, Word };
struct Options {Delimiter delimiter=Delimiter::Auto; Header header=Header::Auto; int skip=0;};
struct Mapping {
  std::array<int,cc_ascii::Roles> col{-1,-1,-1,-1,-1,-1,-1};
  ColorScale color=ColorScale::Byte;
  // Explicit only. Keep the legacy seven-column project mapping intact.
  int intensityValidityColumn=-1;
  int colorValidityColumn=-1;
  std::array<int,cc_ascii::Roles+2> allColumns() const {
    std::array<int,cc_ascii::Roles+2> indices{};
    std::copy(col.begin(),col.end(),indices.begin());
    indices[cc_ascii::Roles]=intensityValidityColumn;
    indices[cc_ascii::Roles+1]=colorValidityColumn;
    return indices;
  }
};
struct Preview {
  QString source,error;Options options;Delimiter delimiter=Delimiter::Space;
  qint64 size=0,mtime=0,prefixBytes=0,headerLine=0;
  QByteArray prefixSha;int width=0;QStringList names;
  QList<QStringList> rows;QList<qint64> lineNumbers;Mapping suggested;bool standard=false;
};
struct Result {
  QString path,error;QJsonObject metadata;std::shared_ptr<QTemporaryDir> stage;bool cancelled=false;
};
Preview inspect(const QString &file, Options options={});
QString mappingError(const Preview &preview,const Mapping &mapping);
Result convert(const Preview &preview,const Mapping &mapping,const QString &root,
               const std::function<bool(int)> &continueAt={});
} // namespace gsw::textpoints
