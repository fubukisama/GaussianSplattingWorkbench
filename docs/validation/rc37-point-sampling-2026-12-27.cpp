// QtCore-only probe for the production PLY reader and partition statistics.
// The Python fixture supplies an existing synthetic source and a new directory.
// This probe emits bucket data on stdout. It does not create a crop manifest.
#include "SourceCropPartition.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <cstdio>

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  const auto a = app.arguments();
  if (a.size() != 5) return 2;
  const QFileInfo src(a[1]), dest(a[2]);
  if (!src.isFile() || src.isSymLink() || src.isJunction() || !src.isAbsolute() ||
      !dest.isAbsolute() || dest.exists() || dest.isSymLink() || dest.isJunction()) return 2;
  if ((a[3] != "m" && a[3] != "cm") ||
      (a[4] != "grid" && a[4] != "inside" && a[4] != "outside")) return 2;
  const double unit = a[3] == "m" ? 1 : 100;
  using namespace gsw::crop;
  Request r;
  r.source = a[1];
  r.region.low = {0, 0, 0};
  r.region.high = {2*unit, 2*unit, 2*unit};
  if (a[4] == "grid") r.region.grid = {2, 2, 2};
  r.region.outside = a[4] == "outside";
  QTemporaryDir spool(dest.dir().filePath("cloud-crop-spool-XXXXXX"));
  if (!spool.isValid() || !dest.dir().mkdir(dest.fileName())) return 2;
  try {
    Partition p(r, QDir(spool.path()), {});
    cropPly(r, QDir(a[2]), p, {});
    std::printf("%lld %lld %s\n", p.readCount(), p.writtenCount(), p.sourceDigest.constData());
    for (auto i = p.buckets().cbegin(); i != p.buckets().cend(); ++i)
      std::printf("%d %lld %lld %lld %.17g %.17g %s.ply\n", i.key(), i->count, i->validColor,
                  i->validIntensity, i->minIntensity, i->maxIntensity, qPrintable(p.stem(i.key())));
  } catch (const Error &e) {
    std::fprintf(stderr, "%s\n", qPrintable(e.text));
    return 1;
  }
}
