#include "WorkspaceDropPlan.h"
#include <QCoreApplication>
#include <QFile>
#include <QTextStream>

int main(int argc, char **argv) {
  QCoreApplication app(argc,argv);
  if (app.arguments().size()!=2) return 2;
  const auto path=app.arguments().at(1);
  QFile input(path);
  if (!input.open(QIODevice::ReadOnly) || input.read(8)!="ASTM-E57") return 2;
  const auto plan=gsw::WorkspaceDropPlan::fromUrls({QUrl::fromLocalFile(path)});
  if (plan.kind==gsw::WorkspaceDropPlan::Kind::Invalid &&
      plan.error==gsw::WorkspaceDropPlan::Error::Unsupported) {
    QTextStream(stdout)<<"E57_ROUTE_UNSUPPORTED\n";
    return 31;
  }
  if (plan.kind!=gsw::WorkspaceDropPlan::Kind::Models || plan.paths.size()!=1) return 2;
  QTextStream(stdout)<<"E57_ROUTE_ACCEPTED\n";
  return 0;
}
