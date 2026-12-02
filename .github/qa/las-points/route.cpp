#include "WorkspaceDropPlan.h"
#include <QCoreApplication>
#include <cstdio>
int main(int argc,char **argv){
 QCoreApplication app(argc,argv);
 if(app.arguments().size()!=3)return 2;
 int unsupported=0;
 for(const auto &s:app.arguments().sliced(1)){
   auto p=gsw::WorkspaceDropPlan::fromUrls({QUrl::fromLocalFile(s)});
   if(p.kind==gsw::WorkspaceDropPlan::Kind::Invalid&&p.error==gsw::WorkspaceDropPlan::Error::Unsupported)++unsupported;
   else if(p.kind!=gsw::WorkspaceDropPlan::Kind::Models||p.paths.size()!=1)return 2;
 }
 if(unsupported==2){std::puts("LAS_LAZ_BOTH_UNSUPPORTED");return 31;}
 if(unsupported==0){std::puts("LAS_LAZ_BOTH_ADMITTED");return 0;}return 2;
}
