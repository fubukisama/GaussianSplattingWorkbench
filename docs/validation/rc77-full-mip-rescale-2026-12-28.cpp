// SPDX-License-Identifier: MIT
// Headless, read-only. Usage: mip-source EXPECTED_ITERATION EXISTING_TRAINING_OUTPUT
// Select an existing Full Mip delivery using the desktop's policy. No rebind.
#include "ModelExport.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <cstdio>

namespace {
QByteArray readBounded(const QString &path, qint64 limit) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() <= 0 || file.size() > limit) return {};
    const auto bytes = file.read(file.size());
    return file.atEnd() && bytes.size() == file.size() ? bytes : QByteArray{};
}

QJsonObject check(const QDir &root, int iteration) {
    const QString prefix = root.absoluteFilePath(
        QStringLiteral(".gsw-deliveries/i%1/model.metric-m").arg(iteration));
    if (gsw::verifiedTrainingDeliveryPath(root.absolutePath(), iteration) != prefix + ".ply") return {};
    const auto report = QJsonDocument::fromJson(readBounded(prefix + ".camera-scale.json", 64*1024*1024)).object();
    const auto qualityBytes = readBounded(prefix + ".quality.json", 1024*1024);
    const auto quality = QJsonDocument::fromJson(qualityBytes).object();
    const auto hash = QString::fromLatin1(QCryptographicHash::hash(qualityBytes, QCryptographicHash::Sha256).toHex());
    const auto identity = report.value("input_data_identity").toString();
    const auto contract = report.value("training_contract").toObject();
    if (report.value("quality_reference").toObject().value("sha256") != hash ||
        quality.value("filter") != "full_mip" || quality.value("quality_accepted") != QJsonValue(false) ||
        quality.value("derived_from_fused_sha256") != report.value("input_sha256") ||
        quality.value("fused_sha256") != report.value("output_sha256") ||
        contract.value("pose_policy") != "locked" || contract.value("input_data_identity") != identity) return {};
    QJsonObject hashes{{"input_data_identity", identity}, {"raw_sha256", quality.value("raw_source_sha256")},
                       {"widths_file_sha256", quality.value("source_filter_widths_sha256")},
                       {"fused_sha256", report.value("input_sha256")}, {"delivery_sha256", report.value("output_sha256")},
                       {"plan_hash", quality.value("plan_hash")}, {"kernel_build_sha256", quality.value("kernel_build_sha256")}};
    const QRegularExpression sha(QStringLiteral("^[0-9a-f]{64}$"));
    for (const auto value : hashes) {
        const auto text = value.toString();
        if (text.size() != 64 || !sha.match(text).hasMatch()) return {};
    }
    hashes.insert("iteration", iteration);
    hashes.insert("scale_status", report.value("scale_status"));
    return hashes;
}
} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    const int iteration = args.value(1).toInt();
    QJsonObject result;
    if (args.size() == 3 && iteration > 0 && !args.at(2).trimmed().isEmpty())
        result = check(QDir(args.at(2)), iteration);
    const bool selected = !result.isEmpty();
    result.insert("schema", "gsw.full_mip_source_check/1");
    result.insert("status", selected ? "selected_existing_delivery" : "unverified_or_incomplete");
    result.insert("model_rescale_supported", false);
    result.insert("quality_verified", false);
    const auto json = QJsonDocument(result).toJson(QJsonDocument::Compact) + '\n';
    return std::fwrite(json.constData(), 1, size_t(json.size()), stdout) == size_t(json.size()) && selected ? 0 : 2;
}
