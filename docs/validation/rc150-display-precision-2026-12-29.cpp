// RC150 synthetic test helper. Call only in the runner's new temporary directory.
#include "PlyPointCloudLoader.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const auto a = app.arguments();
    if (a.size() != 3 || QFileInfo::exists(a[2]) || QFileInfo(a[2]).isSymLink()) return 2;
    const auto cloud = gsw::PlyPointCloudLoader::load(a[1]);
    const auto &info = cloud.coordinates;
    if (!cloud.isValid() || !info.valid || !info.sourceUsesFloat64 ||
        cloud.sourcePositions.size() != cloud.sourceVertexCount ||
        cloud.vertices.size() != cloud.sourceVertexCount) return 3;

    // Independent control: actual populated CPU positions, not transformed bounds.
    std::array<double, 3> gaps{};
    QJsonArray points;
    for (qsizetype i = 0; i < cloud.vertices.size(); ++i) {
        const auto &v = cloud.vertices[i];
        const auto xyz = cloud.sourcePositions[i].toVector3D();
        if (v.sourceIndex != i || xyz.x() != v.x || xyz.y() != v.y || xyz.z() != v.z) return 4;
        points.append(QJsonArray{v.x, v.y, v.z});
        for (int k = 0; k < 3; ++k) {
            const float magnitude = std::abs(xyz[k]);
            const float next = std::nextafter(magnitude, std::numeric_limits<float>::infinity());
            const double gap = std::isfinite(next) ? next - magnitude
                                                   : magnitude - std::nextafter(magnitude, 0.f);
            gaps[k] = std::max(gaps[k], gap / info.displayScale);
        }
    }
    if (!gsw::writeSceneCoordinateReport(a[2], a[1], info, 0., "worldZero")) return 5;
    const QJsonObject output{{"points", points}, {"gap", QJsonArray{gaps[0], gaps[1], gaps[2]}}};
    puts(QJsonDocument(output).toJson(QJsonDocument::Compact).constData());
    return 0;
}
