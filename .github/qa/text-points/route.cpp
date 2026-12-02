#include "WorkspaceDropPlan.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

int main(int argc,char **argv) {
  QCoreApplication app(argc,argv);
  QTemporaryDir temp;if(!temp.isValid())return 2;
  int missing=0;
  for(bool csv:{false,true}){
    const auto path=QDir(temp.path()).filePath(csv?"points.csv":"points.xyz");
    QFile f(path);if(!f.open(QIODevice::NewOnly|QIODevice::WriteOnly))return 2;
    const QByteArray bytes=csv?"x,y,z,red,green,blue\n650000.125,4500000.25,-1.5,2,128,255\n":
                                "650000.125 4500000.25 -1.5 2 128 255\n";
    if(f.write(bytes)!=bytes.size())return 2;f.close();
    const auto p=gsw::WorkspaceDropPlan::fromUrls({QUrl::fromLocalFile(path)});
    if(p.kind==gsw::WorkspaceDropPlan::Kind::Invalid && p.error==gsw::WorkspaceDropPlan::Error::Unsupported)++missing;
    else if(p.kind!=gsw::WorkspaceDropPlan::Kind::Models || p.paths.size()!=1)return 2;
  }
  if(missing==2){std::puts("XYZ_CSV_BOTH_UNSUPPORTED");return 31;}
  if(missing==0){std::puts("XYZ_CSV_BOTH_ADMITTED");return 0;}
  return 2;
}
