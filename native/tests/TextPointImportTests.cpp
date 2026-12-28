#include "TextPointImport.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QtEndian>
#include <bit>
#include <cmath>
#include <cstdio>

using namespace gsw::textpoints;
namespace {
bool ok(bool yes,const char *what){if(!yes)std::fprintf(stderr,"TEXT POINT FAIL: %s\n",what);return yes;}
bool put(const QString &p,const QByteArray &b){QFile f(p);return f.open(QIODevice::WriteOnly)&&f.write(b)==b.size()&&f.flush();}
QByteArray body(const QString &p){
  QFile f(p);if(!f.open(QIODevice::ReadOnly))return {};
  while(!f.atEnd())if(f.readLine().trimmed()=="end_header")return f.readAll();
  return {};
}
double value(const QByteArray &b,int offset){return std::bit_cast<double>(qFromLittleEndian<quint64>(b.constData()+offset));}
}
int main(int argc,char **argv){
  QCoreApplication app(argc,argv);QTemporaryDir tmp;if(!tmp.isValid())return 2;QDir root(tmp.path());
  const auto p=root.filePath("fields.csv");QByteArray first="\xEF\xBB\xBF// scanner\r\nname;Y;Intensity;Z;X;B;R;G\r\n";
  first+="\"site; \"\"A\"\"\";4500000.00000001;0;-.25;650000.000000001;0;1;.5\r\n";
  first+="ignored;4500000.00000002;;-2.5e-1;650000.000000002;0;1;.5\r\n";
  first+="ignored;4500000.00000003;-2.5;-2.5e-1;650000.000000003;NA;1;.5\r\n";
  if(!put(p,first))return 2;
  auto v=inspect(p);auto map=v.suggested;map.color=ColorScale::Unit;
  if(!ok(v.error.isEmpty()&&v.delimiter==Delimiter::Semicolon&&!v.standard&&v.width==8&&v.headerLine==2&&v.rows[0][0]=="site; \"A\""&&
       map.col==std::array<int,7>{4,1,3,6,7,5,2}&&mappingError(v,map).isEmpty(),"quoted CSV, empty cells and actual header roles"))return 2;
  auto res=convert(v,map,root.path());if(!ok(res.stage&&res.metadata["pointCount"].toInteger()==3,qPrintable(res.error)))return 2;
  const auto b=body(res.path);constexpr int stride=24+3+24+1+8+1+1;
  if(!ok(b.size()==stride*3&&value(b,0)==650000.000000001&&value(b,stride+8)==4500000.00000002&&value(b,16)==-.25&&
         quint8(b[24])==255&&quint8(b[25])==128&&b[26]==0&&value(b,35)==.5&&value(b,52)==0.&&b[60]==1&&quint8(b[61])==255&&
         std::isnan(value(b,stride+52))&&b[stride+60]==0&&b[stride+61]==0&&
         b[stride*2+51]==0&&value(b,stride*2+52)==-2.5&&b[stride*2+61]==1,"64-bit coordinates, raw colors, raw intensity, missing and zero"))return 2;
  auto duplicate=map;duplicate.col[0]=duplicate.col[1];auto partial=map;partial.col[4]=-1;
  if(!ok(!mappingError(v,duplicate).isEmpty()&&!mappingError(v,partial).isEmpty(),"duplicate roles and partial RGB refused"))return 2;
  const auto tabs=root.filePath("fields.xyz");
  if(!put(tabs,"# X\tY\tZ\tIntensity\r\n1\t2\t3\t\r\n4\t5\t6\t0\r\n"))return 2;
  auto tp=inspect(tabs);if(!ok(tp.error.isEmpty()&&tp.delimiter==Delimiter::Tab&&tp.rows.size()==2&&tp.suggested.col[6]==3&&
         convert(tp,tp.suggested,root.path()).metadata["validIntensityCount"].toInteger()==1,"comment header and trailing empty tab field do not shift columns"))return 2;
  const auto xyz=root.filePath("old.xyz");if(!put(xyz,"6.50000125e5 4500000.25 -1.5 0 1 255\n"))return 2;
  auto xp=inspect(xyz);if(!ok(xp.standard&&xp.suggested.col[3]==3,"legacy six-column Workbench XYZ fast path"))return 2;
  const auto dirs=[&]{return root.entryList({QStringLiteral("text-points-*")},QDir::Dirs|QDir::NoDotAndDotDot);};
  const auto before=dirs();QByteArray many="x,y,z,red,green,blue\n";for(int i=0;i<1100;++i)many+="1,2,3,0,128,255\n";
  if(!put(p,many))return 2;auto cp=inspect(p);if(!ok(cp.standard,"Workbench CSV fast path"))return 2;
  auto cancel=convert(cp,cp.suggested,root.path(),[](int percent){return percent<72;});
  if(!ok(cancel.cancelled&&!cancel.stage&&dirs()==before,"late cancellation cleans the staged cloud"))return 2;
  if(!put(p,many+"bad,2,3,0,128,255\n"))return 2;
  if(!ok(!convert(cp,cp.suggested,root.path()).error.isEmpty(),"changed source after preview rejected"))return 2;
  cp=inspect(p);auto invalid=convert(cp,cp.suggested,root.path());
  if(!ok(!invalid.stage&&invalid.error.contains("1102")&&dirs()==before,"late malformed coordinate reports original line, no partial work"))return 2;
  if(!put(p,"X,Y,Z\n1,inf,3\n"))return 2;v=inspect(p);
  if(!ok(!mappingError(v,v.suggested).isEmpty(),"nonfinite required coordinate not converted to zero"))return 2;
  for(const auto &data:QList<QByteArray>{
      "NaN NaN NaN\n0 0 0\n1 2 3\n",
      ",,,\n0,0,0,0\n1,2,3,1\n",
      "NaN,NaN,NaN,NaN,NaN,NaN,NaN\n0,0,0,0,0,0,0\n1,2,3,255,2,0,1\n",
      "NaN\tNA\t-\tN/A\n0\t0\t0\t0\n1\t2\t3\t1\n",
      "inf -inf +inf\n0 0 0\n1 2 3\n"}){
    const auto source=data.contains(',')?p:xyz;
    if(!put(source,data))return 2;
    const auto preview=inspect(source);
    const auto rejected=convert(preview,preview.suggested,root.path());
    QFile original(source);
    if(!ok(preview.error.isEmpty()&&preview.headerLine==0&&preview.rows.size()==3&&preview.lineNumbers.front()==1&&
           !mappingError(preview,preview.suggested).isEmpty()&&rejected.error.contains("1")&&!rejected.cancelled&&
           !rejected.stage&&rejected.path.isEmpty()&&dirs()==before&&original.open(QIODevice::ReadOnly)&&original.readAll()==data,
           "invalid first record stays visible and prevents partial import"))return 2;
    Options forced;forced.header=Header::First;
    const auto explicitHeader=inspect(source,forced);
    const auto retry=root.filePath(data.contains(',')?"retry.csv":"retry.xyz");
    if(!put(retry,data.mid(data.indexOf('\n')+1)))return 2;
    const auto valid=inspect(retry);
    auto result=convert(valid,valid.suggested,root.path());
    const auto payload=body(result.path);
    if(!ok(explicitHeader.headerLine==1&&explicitHeader.rows.size()==2&&mappingError(explicitHeader,explicitHeader.suggested).isEmpty()&&
           valid.headerLine==0&&result.stage&&result.metadata["pointCount"].toInteger()==2&&payload.size()>=24&&
           value(payload,0)==0&&value(payload,8)==0&&value(payload,16)==0,
           "explicit header remains selectable and corrected copy retains the origin"))return 2;
  }
  if(!put(p,"first,second,third\n0,0,0\n1,2,3\n"))return 2;
  const auto custom=inspect(p);
  if(!ok(custom.headerLine==1&&convert(custom,custom.suggested,root.path()).metadata["pointCount"].toInteger()==2,
         "custom text labels still detected"))return 2;
  for(const auto &label:QList<QByteArray>{"intensity_valid","E57_Intensity_Valid",
      "gsw_point_intensity_code","gsw_e57_intensity_code","INTENSITY_VALID [0/1]"}){
    if(!put(p,"x,y,z,"+label+"\n0,0,0,1\n1,2,3,0\n"))return 2;
    const auto aux=inspect(p);auto out=convert(aux,aux.suggested,root.path());
    if(!ok(aux.suggested.col[6]==-1&&out.stage&&!out.metadata["hasIntensity"].toBool()&&
           out.metadata["validIntensityCount"].toInteger()==0&&body(out.path).size()==48,
           "a validity flag or display code is not raw intensity"))return 2;
  }
  if(!put(p,"one,two,three,gsw_point_intensity_code\n1,2,3,255\n"))return 2;
  const auto unknown=inspect(p);
  if(!ok(unknown.suggested.col[6]==-1&&!mappingError(unknown,unknown.suggested).isEmpty(),
         "unidentified axes do not reassign metadata by position"))return 2;
  if(!put(p,"# X,Y,Z,gsw_point_intensity_code,Intensity\n0,0,0,1,0\n1,2,3,0,NA\n"))return 2;
  const auto code=inspect(p);auto raw=convert(code,code.suggested,root.path());
  const auto bytes=body(raw.path);
  if(!ok(code.suggested.col[6]==4&&raw.stage&&raw.metadata["validIntensityCount"].toInteger()==1&&
         bytes.size()==68&&value(bytes,24)==0&&bytes[32]==1&&std::isnan(value(bytes,58))&&bytes[66]==0,
         "display code does not hide the raw measurement or turn missing data into zero"))return 2;
  for(const auto &head:QList<QByteArray>{"intensity,intensity_valid","I,Reflectance"}){
    if(!put(p,"X,Y,Z,"+head+"\n0,0,0,0,1\n1,2,3,NA,0\n"))return 2;
    const auto a=inspect(p);auto explicitMap=a.suggested;explicitMap.col[6]=3;
    auto chosen=convert(a,explicitMap,root.path());
    if(!ok(a.suggested.col[6]==-1&&chosen.stage&&body(chosen.path)==bytes,
           "ambiguous intensity needs explicit selection and preserves selected zero and missing readings"))return 2;
  }
  {
    const QByteArray heading="X,Y,Z,intensity,intensity_valid\n";
    const QByteArray values=heading+"0,0,0,0,1\n1,2,3,-9999,0\n2,3,4,42,1\n3,4,5,NA,0\n";
    if(!put(p,values))return 2;
    const auto a=inspect(p);auto selected=a.suggested;
    if(!ok(selected.intensityValidityColumn==-1&&selected.col[6]==-1,"no automatic intensity flag"))return 2;
    selected.col[6]=3;
    const auto plain=convert(a,selected,root.path());
    if(!ok(plain.stage&&plain.metadata["validIntensityCount"].toInteger()==3&&
           plain.metadata["intensityRange"].toArray()==QJsonArray{-9999,42}&&
           !plain.metadata.contains("intensityValidityColumnZeroBased")&&!plain.metadata.contains("intensityValidValue"),
           "no flag selection keeps raw-only behavior"))return 2;
    selected.intensityValidityColumn=4;
    const auto masked=convert(a,selected,root.path());
    const auto data=body(masked.path);
    constexpr int step=34;
    if(!ok(masked.stage&&masked.metadata["pointCount"].toInteger()==4&&
           masked.metadata["validIntensityCount"].toInteger()==2&&masked.metadata["intensityRange"].toArray()==QJsonArray{0,42}&&
           masked.metadata["columnsZeroBased"]==plain.metadata["columnsZeroBased"]&&
           masked.metadata["intensityValidityColumnZeroBased"].toInt()==4&&masked.metadata["intensityValidValue"].toInt()==1&&
           data.size()==step*4&&value(data,24)==0&&data[32]==1&&data[33]==1&&
           value(data,step+24)==-9999&&data[step+32]==0&&data[step+33]==0&&
           value(data,2*step+24)==42&&data[2*step+32]==1&&quint8(data[2*step+33])==255&&
           std::isnan(value(data,3*step+24))&&data[3*step+32]==0&&data[3*step+33]==0,
           "explicit flags preserve raw values and exclude invalid readings from range and display"))return 2;
    const auto active=dirs();
    for(int index:{-2,0,3,5,256}){
      auto wrong=selected;wrong.intensityValidityColumn=index;
      if(!ok(!mappingError(a,wrong).isEmpty(),"reused or out-of-bounds validity column refused"))return 2;
    }
    auto noReading=selected;noReading.col[6]=-1;
    if(!ok(!mappingError(a,noReading).isEmpty(),"validity requires a raw intensity column"))return 2;
    const auto cancelled=convert(a,selected,root.path(),[](int pc){return pc<100;});
    if(!ok(cancelled.cancelled&&!cancelled.stage&&cancelled.path.isEmpty()&&dirs()==active,"cancel masked import before commit"))return 2;
    for(const auto &row:QList<QByteArray>{"0,2","0,-1","0,1.0","0,01","0,NA","0,","0,true","NA,1",",1","bad,0","inf,0"}){
      const auto input=heading+"1,2,3,"+row+"\n";
      if(!put(p,input))return 2;
      const auto malformed=inspect(p);
      const auto refused=convert(malformed,selected,root.path());
      QFile source(p);
      if(!ok(!mappingError(malformed,selected).isEmpty()&&refused.error.contains("2")&&!refused.stage&&
             refused.path.isEmpty()&&dirs()==active&&source.open(QIODevice::ReadOnly)&&source.readAll()==input,
             "unknown flag, contradictory valid reading or invalid numeric field rejected"))return 2;
    }
    if(!put(p,heading+QByteArray("0,0,0,0,1\n").repeated(23)+"1,2,3,0,?\n"))return 2;
    const auto late=inspect(p);
    const auto rejected=convert(late,selected,root.path());
    if(!ok(mappingError(late,selected).isEmpty()&&rejected.error.contains("25")&&!rejected.stage&&
           rejected.path.isEmpty()&&dirs()==active,"validate flags after preview with original line numbers"))return 2;
    if(!put(tabs,"0\t0\t0\t0\t0\n1\t2\t3\tNA\t0\n"))return 2;
    const auto none=convert(inspect(tabs),selected,root.path());
    if(!ok(none.stage&&none.metadata["validIntensityCount"].toInteger()==0&&!none.metadata.contains("intensityRange"),
           "all masked XYZ has no manufactured range"))return 2;
  }
  {
    const QByteArray heading="Z[mm],X[mm],Y[mm],B,R,G,text_color_valid,intensity,intensity_valid\n";
    const QByteArray values=heading+"0,0,0,0,0,0,1,0,1\n3,1,2,0,0,0,0,17,1\n6,4,5,3,1,2,1,-9999,0\n";
    if(!put(p,values))return 2;
    const auto a=inspect(p);auto selected=a.suggested;
    if(!ok(selected.colorValidityColumn==-1&&selected.intensityValidityColumn==-1&&
           selected.col==std::array<int,7>{1,2,0,4,5,3,-1},"color and intensity flags never inferred"))return 2;
    selected.col[6]=7;selected.intensityValidityColumn=8;
    const auto plain=convert(a,selected,root.path());
    if(!ok(plain.stage&&plain.metadata["validColorCount"].toInteger()==3&&
           !plain.metadata.contains("colorValidityColumnZeroBased")&&!plain.metadata.contains("colorValidValue"),
           "no color flag keeps all complete RGB triples"))return 2;
    selected.colorValidityColumn=6;
    const auto masked=convert(a,selected,root.path());
    const auto data=body(masked.path),old=body(plain.path);
    if(!ok(masked.stage&&masked.metadata["validColorCount"].toInteger()==2&&
           masked.metadata["validIntensityCount"].toInteger()==2&&masked.metadata["intensityRange"].toArray()==QJsonArray{0,17}&&
           masked.metadata["columnsZeroBased"]==plain.metadata["columnsZeroBased"]&&
           masked.metadata["intensityValidityColumnZeroBased"].toInt()==8&&
           masked.metadata["colorValidityColumnZeroBased"].toInt()==6&&masked.metadata["colorValidValue"].toInt()==1&&
           data.size()==stride*3&&data.mid(24,3)==QByteArray(3,0)&&data[51]==1&&
           data.mid(stride+24,3)==QByteArray(3,char(160))&&data[stride+51]==0&&
           data.left(stride+24)==old.left(stride+24)&&data.mid(stride+27,24)==old.mid(stride+27,24)&&
           data.mid(stride+52)==old.mid(stride+52),"true black, placeholder black and independent intensity mask"))return 2;
    const auto active=dirs();
    const auto rejects=[&](const Mapping &m){
      const auto r=convert(a,m,root.path());
      return !mappingError(a,m).isEmpty()&&!r.stage&&r.path.isEmpty()&&!r.error.isEmpty()&&dirs()==active;
    };
    for(int index:{-2,0,3,7,8,9,256}){
      auto wrong=selected;wrong.colorValidityColumn=index;
      if(!ok(rejects(wrong),"color flag must be in range and distinct from all readings and flags"))return 2;
    }
    auto incomplete=selected;incomplete.col[3]=-1;
    if(!ok(rejects(incomplete),"partial RGB with color flag rejected"))return 2;
    incomplete.col[4]=incomplete.col[5]=-1;
    if(!ok(rejects(incomplete),"no RGB with color flag rejected"))return 2;
    const QByteArray simple="X,Y,Z,R,G,B,color_valid\n";
    for(const auto &row:QList<QByteArray>{"1,2,3,","1,2,3,NA","1,2,3,2","1,2,3,-1","1,2,3,1.0","1,2,3,01",
          "1,2,3,true","NaN,2,3,1","1,,3,1","1,2,inf,1","1,2,256,0","1,-1,2,0","1,inf,3,0"}){
      const auto input=simple+"1,2,3,"+row+"\n";
      if(!put(p,input))return 2;
      const auto preview=inspect(p);auto flagged=preview.suggested;flagged.colorValidityColumn=6;
      const auto refused=convert(preview,flagged,root.path());QFile original(p);
      if(!ok(!mappingError(preview,flagged).isEmpty()&&refused.error.contains("2")&&!refused.stage&&
             refused.path.isEmpty()&&dirs()==active&&original.open(QIODevice::ReadOnly)&&original.readAll()==input,
             "invalid flag, missing valid color or invalid channel blocks import"))return 2;
    }
    if(!put(p,simple+QByteArray("0,0,0,1,2,3,1\n").repeated(23)+"1,2,3,0,0,0,?\n"))return 2;
    const auto late=inspect(p);auto flag=late.suggested;flag.colorValidityColumn=6;
    const auto rejected=convert(late,flag,root.path());
    if(!ok(mappingError(late,flag).isEmpty()&&rejected.error.contains("25")&&!rejected.stage&&
           rejected.path.isEmpty()&&dirs()==active,"late bad color flag never publishes a partial cloud"))return 2;
    for(auto scale:{ColorScale::Byte,ColorScale::Word,ColorScale::Unit}){
      const QByteArray channel=scale==ColorScale::Byte?"255":scale==ColorScale::Word?"65535":"0.5";
      if(!put(tabs,"0\t0\t0\t"+channel+"\t0\t0\t1\n1\t2\t3\t"+channel+"\tNA\t0\t0\n"))return 2;
      const auto input=inspect(tabs);auto m=input.suggested;m.col[6]=-1;m.color=scale;m.colorValidityColumn=6;
      const auto result=convert(input,m,root.path());const auto b=body(result.path);
      if(!ok(result.stage&&result.metadata["validColorCount"].toInteger()==1&&b.size()==104&&
             quint8(b[24])==(scale==ColorScale::Unit?128:255)&&b[51]==1&&b[103]==0&&
             b.mid(76,3)==QByteArray(3,char(160))&&value(b,79)==channel.toDouble()&&std::isnan(value(b,87)),
             "explicit flag with headerless XYZ, byte, word or normalized RGB"))return 2;
    }
  }
  {
    constexpr int lineBytes=256*1024;
    // A full physical line followed by a short last line must leave no stale
    // bytes in the parsed data or the two source hashes.
    const QByteArray pair="1,2,3"+QByteArray(lineBytes-7,' ')+"\r\n4,5,6";
    const QByteArray prefix="X,Y,Z\n"+QByteArray("0,0,0\n").repeated(22);
    const auto active=dirs();
    for(const auto &leading:{QByteArray{},prefix}){
      const auto data=leading+pair;
      if(!put(p,data))return 2;
      const auto preview=inspect(p);
      const auto result=convert(preview,preview.suggested,root.path());
      const auto points=body(result.path);
      const auto sha=QCryptographicHash::hash(data,QCryptographicHash::Sha256).toHex();
      if(!ok(result.stage&&points.size()==(leading.isEmpty()?2:24)*24&&
             value(points,points.size()-24)==4&&value(points,points.size()-8)==6&&
             result.metadata["sourceSha256"].toString().toLatin1()==sha,
             "line limit includes CRLF, short unterminated tail and exact SHA preserved"))return 2;
    }
    if(!put(p,prefix+' '+pair))return 2;
    const auto preview=inspect(p);
    const auto result=convert(preview,preview.suggested,root.path());
    QFile source(p);
    if(!ok(preview.error.isEmpty()&&result.error.contains("24")&&result.error.contains("256 KiB")&&
           !result.stage&&result.path.isEmpty()&&dirs()==active&&
           source.open(QIODevice::ReadOnly)&&source.readAll()==prefix+' '+pair,
           "over-limit physical line after preview rejects the whole file"))return 2;
  }
  const auto working=[&](const QByteArray &heading,int remap=-1){
    if(!put(p,heading+"\n3000,1000,2000,42\n"))return QByteArray{};
    const auto preview=inspect(p);auto mapping=preview.suggested;
    if(remap>=0)mapping.col[0]=remap;
    const auto converted=convert(preview,mapping,root.path());
    QFile file(converted.path);
    return converted.stage&&file.open(QIODevice::ReadOnly)?file.readAll():QByteArray{};
  };
  const auto repeated=working("// X[cm],Y[cm],Z[cm],id\nZ[mm],X[mm],Y[mm],id");
  if(!ok(repeated.contains("\ncomment unit mm\n")&&value(repeated.right(24),0)==1000.&&
         value(repeated.right(24),16)==3000.,"real header takes priority over commented column hints"))return 2;
  if(!put(p,"# X,Y,Z,note1,note2,note3\n1,2,3,X,Y,Z\n4,5,6,A,B,C\n"))return 2;
  const auto labelled=inspect(p);
  if(!ok(labelled.headerLine==0&&labelled.rows.size()==2&&
         convert(labelled,labelled.suggested,root.path()).metadata["pointCount"].toInteger()==2,
         "axis-like labels do not hide the first point under a comment mapping"))return 2;
  const auto millimetres=working("Z[mm],X (mm),Y[mm],id");
  if(!ok(millimetres.contains("\ncomment unit mm\n")&&
      value(millimetres.right(24),0)==1000.&&value(millimetres.right(24),16)==3000.,
      "explicit units on mapped axes survive without rescaling source numbers"))return 2;
  if(!ok(working("Height(cm),Easting[cm],Northing[cm],id").contains("\ncomment unit cm\n")&&
         working("Z[m],X[m],Y[m],id").contains("\ncomment unit m\n"),"metre and centimetre declarations"))return 2;
  for(const auto &bytes:{working("Z[m],X[mm],Y[m],id"),working("Z[mm],X[mm],Y,id"),
          working("Z[mm],X[mm],Y[mm],id",3),working("Z,X,Y,id"),working("Z[ft],X[ft],Y[ft],id"),
          working("Z[mm],X[m][mm],Y[mm],id"),working("# Z[mm],X[mm],Y[mm],id")})
    if(!ok(!bytes.isEmpty()&&!bytes.contains("comment unit "),"ambiguous or unlabelled columns stay uncalibrated"))return 2;
  std::puts("TEXT_POINT_FIELDS_PASS");return 0;
}
