// Isolate a public loader operation in a separate remote process so that the
// failing input is identifiable even when the underlying codec terminates it.
#include "LasPointIO.h"
#include <QCoreApplication>
#include <QDir>
#include <QTemporaryDir>
#include <cstdio>
int main(int argc,char **argv){
 QCoreApplication app(argc,argv);auto a=app.arguments();if(a.size()!=3)return 2;QTemporaryDir root;if(!root.isValid())return 3;
 auto x=gsw::lidar::importCloud(a[2],root.path(),[&](int p){return a[1]=="cancel"&&p>=40;});
 if(x.ok){std::puts("IMPORTED");return 0;}if(x.cancelled){std::puts("CANCELLED");return 10;}
 if(!x.error.isEmpty()&&!x.stage){std::puts("REFUSED_WITHOUT_LAYER");return 11;}return 25;
}
