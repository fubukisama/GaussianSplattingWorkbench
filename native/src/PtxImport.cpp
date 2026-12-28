#include "PtxImport.h"
#include "TextPointRecord.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QVarLengthArray>
#include <charconv>

namespace gsw::ptx {
namespace {
using Vec = std::array<double,3>;
using Axes = std::array<Vec,3>;
constexpr int maxScans = 4096;
constexpr qint64 lineLimit = 4096;
constexpr qsizetype bufferLimit = 512 * 1024;
// Importer limits, not estimates of the scanner's range or accuracy.
constexpr qint64 maxCells = 2147483647;
constexpr double maxMetres = 1e9;
constexpr double tolerance = 1e-5;
struct Failure { QString message; };
struct Cancel {};
[[noreturn]] void changed() {
  throw Failure{QCoreApplication::translate("Workbench","预览后或导入期间源文件发生变化，请重新打开。")};
}
[[noreturn]] void writeError() {
  throw Failure{QCoreApplication::translate("Workbench","无法完整写入点云工作文件，请检查可用空间。")};
}
[[noreturn]] void readError() {
  throw Failure{QCoreApplication::translate("Workbench","无法读取文本点云文件。")};
}

struct Scan {
  qint64 columns=0, rows=0, count=0, colors=0;
  Vec position{}, translation{};
  Axes axes{}, rotation{};
  bool rgb=false;
  double low=1., high=0.;
};

bool rotationValid(const Axes &r) {
  for (int i=0;i<3;++i) {
    for (int j=0;j<=i;++j) {
      double dot=0;
      for (int k=0;k<3;++k) dot+=r[i][k]*r[j][k];
      if (!std::isfinite(dot) || std::abs(dot-(i==j?1.:0.))>tolerance) return false;
    }
  }
  const auto &[a,b,c]=r;
  return (a[1]*b[2]-a[2]*b[1])*c[0]+(a[2]*b[0]-a[0]*b[2])*c[1]+
         (a[0]*b[1]-a[1]*b[0])*c[2]>0.;
}

// One physical line per record. Numeric conversion is locale-independent.
// A token must be entirely consumed, including on missing cells.
struct Reader {
  QFile &file;
  QCryptographicHash hash{QCryptographicHash::Sha256};
  qint64 number=0;
  std::array<char,lineLimit+2> bytes{};
  const char *cursor=nullptr, *end=nullptr;

  [[noreturn]] void invalid() const {
    throw Failure{QCoreApplication::translate("Workbench","第 %1 行不符合 Cyclone PTX 格式。请检查列数、行数、数值和文件是否完整。").arg(number)};
  }
  void spaces() {
    while (cursor!=end && (*cursor==' ' || *cursor=='\t')) ++cursor;
  }
  void next() {
    ++number;
    const qint64 n=file.readLine(bytes.data(),qint64(bytes.size()));
    if (file.error()!=QFileDevice::NoError) readError();
    if (n<=0 || n>lineLimit) invalid();
    hash.addData(QByteArrayView(bytes.data(),n));
    cursor=bytes.data();
    end=cursor+n;
    if (end[-1]=='\n') {
      --end;
      if (end!=cursor && end[-1]=='\r') --end;
    }
    spaces();
  }
  template<class T> T value() {
    if (cursor!=end && *cursor=='+') {
      ++cursor;
      if (cursor==end || *cursor=='-') invalid();
    }
    T result{};
    const auto parsed=std::from_chars(cursor,end,result);
    if (parsed.ec!=std::errc() || !std::isfinite(result)) invalid();
    cursor=parsed.ptr;
    if (cursor!=end && *cursor!=' ' && *cursor!='\t') invalid();
    spaces();
    return result;
  }
  void finish() const { if (cursor!=end) invalid(); }
  qint64 dimension() {
    next();
    const auto n=value<qint64>();
    if (n<=0 || n>maxCells) invalid();
    finish();
    return n;
  }
  void checkPoint(const Vec &v) const {
    for (double x:v) if (!std::isfinite(x) || std::abs(x)>maxMetres)
      throw Failure{QCoreApplication::translate("Workbench","PTX 第 %1 行的坐标超出支持范围（每轴 ±10⁹ m）。").arg(number)};
  }
  Vec triple() { return {value<double>(),value<double>(),value<double>()}; }
  Vec row() {
    next();
    const auto v=triple();
    finish();
    return v;
  }
  void header(Scan &s) {
    s.columns=dimension();
    s.rows=dimension();
    if (s.columns>maxCells/s.rows) invalid();
    s.position=row();
    checkPoint(s.position);
    for (auto &r:s.axes) r=row();
    const auto verify=[&](bool valid) {
      if (!valid) throw Failure{QCoreApplication::translate("Workbench","PTX 第 %1 行附近的站轴或矩阵无效。仅支持正交右手轴和末行平移的刚体矩阵。").arg(number)};
    };
    verify(rotationValid(s.axes));
    for (auto &r:s.rotation) {
      next();
      r=triple();
      verify(value<double>()==0.);
      finish();
    }
    verify(rotationValid(s.rotation));
    next();
    s.translation=triple();
    checkPoint(s.translation);
    verify(value<double>()==1.);
    finish();
  }
  template<class Emit> void point(Scan &s,qint64 cell,const Emit &consume) {
    next();
    const Vec local=triple();
    checkPoint(local);
    textpoints::record::Parsed p;
    p.intensity=value<double>();
    p.iValid=true;
    if (p.intensity<0 || p.intensity>1)
      throw Failure{QCoreApplication::translate("Workbench","PTX 第 %1 行的强度必须在 0 到 1 之间。").arg(number)};
    if (!cell) s.rgb=cursor!=end;
    if (s.rgb) {
      for (double &v:p.rgb) {
        const int c=value<int>();
        if (c<0 || c>255) invalid();
        v=c;
      }
    }
    finish();
    if (local==Vec{}) return;
    // Cyclone KB 105: row vector [x y z 1] times the point matrix only.
    // The registered scanner pose may refer to a different UCS.
    for (int j=0;j<3;++j)
      p.xyz[j]=local[0]*s.rotation[0][j]+local[1]*s.rotation[1][j]+
               local[2]*s.rotation[2][j]+s.translation[j];
    checkPoint(p.xyz);
    p.rgbValid=s.rgb && p.rgb!=Vec{};
    s.colors+=p.rgbValid;
    ++s.count;
    s.low=std::min(s.low,p.intensity);
    s.high=std::max(s.high,p.intensity);
    consume(p,local,quint32(cell));
  }
};

QJsonArray vec(const Vec &v) { return {v[0],v[1],v[2]}; }
QJsonObject provenance(const Scan &s,int index,const QFileInfo &info,const QString &digest,const QString &sourceKey) {
  QJsonArray axes,matrix;
  for (const auto &r:s.axes) axes.append(vec(r));
  for (const auto &r:s.rotation) { auto a=vec(r); a.append(0); matrix.append(a); }
  auto translation=vec(s.translation);
  translation.append(1);
  matrix.append(translation);
  // Immutable source data only. Never claim current point counts, bounds,
  // units or frame in a comment which a later crop or bake may preserve.
  return {{"schema","gsw.ptx_source/1"},{"format","Cyclone ASCII"},{"sourceFile",info.fileName()},
          {"sourceSha256",digest},{"sourceKey",sourceKey},{"index",index},
          {"columns",s.columns},{"rows",s.rows},{"fields",s.rgb?7:4},{"sourceUnit","m"},
          {"scannerPosition",vec(s.position)},{"scannerAxes",axes},{"pointMatrixRows",matrix},
          {"cellOrder","file"},{"sourceCellCount",s.rows*s.columns},{"sourcePointCount",s.count},{"missingCells",s.rows*s.columns-s.count}};
}

void write(QSaveFile &out,const auto &bytes) {
  if (out.write(bytes.constData(),bytes.size())!=bytes.size()) writeError();
}
} // namespace

Result readCyclone(const QString &source,const QString &workspaceRoot,const std::function<bool(int)> &continueAt) {
  Result result;
  try {
    const auto tick=[&](int p) { if (continueAt && !continueAt(p)) throw Cancel{}; };
    tick(0);
    const QFileInfo info(source);
    if (!info.isFile() || !info.isReadable() || !QFileInfo(workspaceRoot).isDir()) readError();
    const qint64 size=info.size();
    const auto stamp=info.lastModified();
    const QString path=info.canonicalFilePath();
    if (path.isEmpty()) readError();
    const QString key=QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(),QCryptographicHash::Sha256).toHex());
    QList<Scan> scans;
    QList<Layer> layers;
    QString digest;
    std::shared_ptr<QTemporaryDir> stage;
    // Pass one validates the complete file without staging anything. Pass two
    // reads it again, writing bounded chunks and checking the exact byte hash.
    for (int pass=0;pass<2;++pass) {
      if (pass) {
        tick(50);
        stage=std::make_shared<QTemporaryDir>(QDir(workspaceRoot).filePath(QStringLiteral("ptx-stations-XXXXXX")));
        if (!stage->isValid()) writeError();
      }
      QFile file(source);
      if (!file.open(QIODevice::ReadOnly)) readError();
      Reader reader{file};
      int index=0;
      while (!file.atEnd()) {
        if (++index>maxScans)
          throw Failure{QCoreApplication::translate("Workbench","PTX 文件最多支持 4096 个扫描站。")};
        Scan s;
        reader.header(s);
        QSaveFile out;
        // Only this station appends to the payload. Keep its allocation across
        // complete-record writes without implicit sharing per field.
        QVarLengthArray<char> data;
        QJsonObject meta;
        if (pass) {
          if (index>scans.size()) changed();
          const auto &before=scans.at(index-1);
          const auto origin=provenance(before,index,info,digest,key);
          const auto encoded=QJsonDocument(origin).toJson(QJsonDocument::Compact).toBase64();
          const auto folder=info.dir().dirName();
          const auto prefix=folder.isEmpty()?QString():folder+QStringLiteral(" / ");
          const QString name=prefix+info.fileName()+QStringLiteral(" · #")+QString::number(index)+
                             QStringLiteral(" · ")+key.left(10);
          meta={{"schema","gsw.text_points/1"},{"name",name},{"sourceSha256",digest},{"ptxSource",origin},
                {"pointCount",before.count},{"hasRgb",before.colors>0},{"validColorCount",before.colors},
                {"rgbMaximum",255},{"hasIntensity",true},{"validIntensityCount",before.count},
                {"intensityRange",QJsonArray{before.low,before.high}}};
          out.setFileName(QDir(stage->path()).filePath(QStringLiteral("station-%1.ply").arg(index)));
          if (!out.open(QIODevice::WriteOnly)) writeError();
          QByteArray header="ply\nformat binary_little_endian 1.0\ncomment unit m\ncomment gsw_ptx_source "+encoded+
                            "\nelement vertex "+QByteArray::number(before.count)+"\n";
          textpoints::record::properties(header,before.rgb,true);
          header+="property double ptx_local_x\nproperty double ptx_local_y\nproperty double ptx_local_z\n"
                  "property uint ptx_cell\nend_header\n";
          write(out,header);
          data.reserve(bufferLimit+128);
        }
        for (qint64 cell=0;cell<s.rows*s.columns;++cell) {
          if ((cell&1023)==0) {
            if (file.pos()>size) changed();
            tick(50*pass+int(49.*double(file.pos())/double(std::max<qint64>(1,size))));
          }
          reader.point(s,cell,[&](const auto &p,const Vec &local,quint32 id) {
            if (!pass) return;
            const auto &before=scans.at(index-1);
            textpoints::record::append(data,p,before.rgb,true,255.,before.low,before.high);
            for (double x:local) textpoints::record::real64(data,x);
            const quint32 le=qToLittleEndian(id);
            data.append(reinterpret_cast<const char*>(&le),4);
            if (data.size()>=bufferLimit) { write(out,data); data.resize(0); }
          });
        }
        if (!s.count)
          throw Failure{QCoreApplication::translate("Workbench","第 %1 个 PTX 扫描站没有有效三维点，整份文件未导入。").arg(index)};
        if (!pass) scans.append(s);
        else {
          if (s.count!=scans.at(index-1).count || s.rgb!=scans.at(index-1).rgb) changed();
          write(out,data);
          if (!out.commit()) writeError();
          layers.append({out.fileName(),meta});
        }
      }
      if (file.error()!=QFileDevice::NoError) readError();
      if (pass) tick(100);
      const QFileInfo after(source);
      const auto sha=QString::fromLatin1(reader.hash.result().toHex());
      if (file.pos()!=size || after.size()!=size || after.lastModified()!=stamp ||
          after.canonicalFilePath()!=path || (pass && (sha!=digest || index!=scans.size()))) changed();
      if (!index) throw Failure{QCoreApplication::translate("Workbench","没有可导入的点。")};
      digest=sha;
    }
    result.layers=std::move(layers);
    result.stage=std::move(stage);
  } catch (const Cancel &) { result.cancelled=true; }
    catch (const Failure &e) { result.error=e.message; }
    catch (const std::bad_alloc &) { result.error=QCoreApplication::translate("Workbench","可用内存不足，未导入文本点云。"); }
  return result;
}
} // namespace gsw::ptx
