// Synthetic SPZ producer for the unmodified, extension-aware Niantic library.
// Its output is only a small coordinate convention test, with no observed site.
#include "load-spz.h"
#include "coordinate-system-adobe.h"
#include "georeference-niantic.h"
#include <array>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace {
namespace fs = std::filesystem;
using Axis = spz::SpzExtensionCoordinateSystemAdobe;
using Geo = spz::SpzExtensionGeoreferenceNiantic;
using System = spz::CoordinateSystem;
void require(bool ok, const char *why) {
  if (!ok) throw std::runtime_error(why);
}
spz::GaussianCloud localCloud() {
  spz::GaussianCloud c;
  c.numPoints = 3;
  c.shDegree = 1;
  c.antialiased = true;
  c.positions = {1.25f,-2.5f,3.75f, -4.125f,.25f,-.5f, .125f,2.75f,-3.f};
  c.rotations = {0,0,0,1, .5f,.5f,-.5f,.5f, 0,-.6f,0,.8f};
  c.scales = {-2,-3,-1, -3,-2,-1, -1,-3,-2};
  c.alphas = {0,-1,1};
  c.colors = {.125f,.25f,.375f, -.5f,0,.5f, .75f,-.25f,-.75f};
  for (int i=0;i<27;++i) c.sh.push_back(((i%7)-3)*.125f);
  return c;
}
void writeOne(const fs::path &path, unsigned version, bool alternate, bool locate) {
  auto c = localCloud();
  const auto stored = alternate ? System::RDF : System::RUB;
  if (alternate) {
    auto axes = std::make_shared<Axis>();
    axes->coordinateSystem = stored;
    c.extensions.push_back(axes);
  }
  auto geo = std::make_shared<Geo>();
  geo->crs = "EPSG:9988";
  geo->epoch = 2026.5;
  geo->origin = {4194304.03125, -3145728.0625, 3620000.125};
  geo->rotation = {.5,.5,.5,.5}; // Hamilton xyzw. RUB (x,y,z) maps to (z,x,y).
  geo->scale = 1.125;
  if (locate) c.extensions.push_back(geo);
  spz::PackOptions pack;
  pack.from = System::RUB;
  pack.version = version;
  require(spz::saveSpz(c,pack,path.string()), "official saveSpz failed");
  const auto packed = spz::loadSpzPacked(path.string());
  require(!packed.hadSkippedExtensions && packed.numPoints==3 &&
          spz::getPackedCoordinateSystem(packed.extensions)==stored, "packed axes");
  spz::UnpackOptions unpack;
  unpack.to = System::RUB;
  const auto check = spz::loadSpz(path.string(),unpack);
  require(check.positions==localCloud().positions && check.shDegree==1 &&
          check.antialiased && check.extensions.size()==c.extensions.size(), "local RUB readback");
  const auto axes = spz::findExtensionByType<Axis>(check.extensions);
  const auto g = spz::findExtensionByType<Geo>(check.extensions);
  require(bool(axes)==alternate && (!axes || axes->coordinateSystem==stored), "axis tag");
  require(bool(g)==locate && (!g || (g->origin==geo->origin && g->rotation==geo->rotation &&
          g->scale==geo->scale && g->epoch==geo->epoch && g->crs==geo->crs &&
          g->crsEncoding==geo->crsEncoding)), "georeference tag");
  unpack.to = System::RDF;
  const auto rdf = spz::loadSpz(path.string(),unpack);
  auto expected = localCloud().positions;
  for (size_t i=0;i<expected.size();++i) if (i%3) expected[i] = -expected[i];
  require(rdf.positions==expected, "RDF readback");
  std::cout << "verified " << path.filename().string() << '\n';
}
} // namespace

int main(int argc, char **argv) {
  try {
    require(argc==2 && spz::hasExtensionSupport(), "expected one new directory and extension support");
    const fs::path dir(argv[1]);
    require(fs::create_directory(dir), "new output directory required");
    writeOne(dir/"standard3.spz",3,false,false);
    writeOne(dir/"standard4.spz",4,false,false);
    writeOne(dir/"geo4.spz",4,false,true);
    writeOne(dir/"axis4.spz",4,true,false);
    writeOne(dir/"combined4.spz",4,true,true);
    return 0;
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 2;
  }
}
