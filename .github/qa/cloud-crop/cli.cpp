// Small file-only driver for early CI feedback. Full CI runs the same cases
// against the actual desktop EXE and also drives its real native UI.
#include "SourceCloudCrop.h"
#include <QCoreApplication>
int main(int argc,char **argv){
  QCoreApplication app(argc,argv);const auto a=app.arguments();
  if(a.size()==3&&a[1]=="--internal-cloud-crop")return gsw::crop::workerMain(a[2]);
  return a.size()>1&&a[1]=="--crop-point-cloud"?gsw::crop::commandLine(a):2;
}
