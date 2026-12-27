#include "SystemResourceProbe.h"

#ifdef Q_OS_LINUX
#include "LinuxMemoryProbe.h"
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#endif

#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QTest>

class SystemResourceProbeTests final : public QObject {
  Q_OBJECT
private slots:
  void systemMemoryRemainsAvailableWithoutAGraphicsContext();
  void softwareRenderingDoesNotInventDedicatedGpuMemory();
#ifdef Q_OS_LINUX
  void linuxAvailableAndStrictCommit();
  void linuxRejectsInvalidMeasurements();
  void linuxUnifiedLimitsAndAncestors();
  void linuxLegacyMemoryController();
  void linuxSubtreeMountDoesNotHideParentLimit();
#endif
};

void SystemResourceProbeTests::systemMemoryRemainsAvailableWithoutAGraphicsContext() {
  const auto snapshot = gsw::SystemResourceProbe::probe();
  QVERIFY(snapshot.systemMemoryKnown);
  QVERIFY(snapshot.physicalTotalBytes > 0);
  QCOMPARE(snapshot.gpuSource, gsw::GpuProbeSource::Unavailable);
  QCOMPARE(snapshot.gpuDedicatedBytes, qint64(0));
  QCOMPARE(snapshot.gpuAvailableBytes, qint64(0));
}

void SystemResourceProbeTests::softwareRenderingDoesNotInventDedicatedGpuMemory() {
  QSurfaceFormat format;
  format.setVersion(3, 3);
  format.setProfile(QSurfaceFormat::CoreProfile);
  QOpenGLContext context;
  context.setFormat(format);
  QVERIFY(context.create());
  QOffscreenSurface surface;
  surface.setFormat(context.format());
  surface.create();
  QVERIFY(context.makeCurrent(&surface));
  const auto *rawRenderer = context.functions()->glGetString(GL_RENDERER);
  QVERIFY(rawRenderer != nullptr);
  const QByteArray renderer(reinterpret_cast<const char *>(rawRenderer));
  qInfo() << "Resource probe real renderer:" << renderer;
  const bool software = renderer.toLower().startsWith("llvmpipe") ||
                        renderer.toLower().startsWith("softpipe");
  if (qEnvironmentVariableIsSet("GSW_EXPECT_SOFTWARE_RENDERER")) {
    QVERIFY2(software, "CI must exercise the real software renderer, not skip its probe");
  }
  if (!software) {
    QSKIP("Software-only probe coverage requires llvmpipe/softpipe; hardware budget tests remain enabled");
  }
  for (int sample = 0; sample < 3; ++sample) {
    const auto snapshot = gsw::SystemResourceProbe::probe(&context);
    QCOMPARE(snapshot.adapterName.toLatin1(), renderer);
    QVERIFY(snapshot.systemMemoryKnown);
    QVERIFY(snapshot.physicalTotalBytes > 0);
    QCOMPARE(snapshot.gpuSource, gsw::GpuProbeSource::Unavailable);
    QCOMPARE(snapshot.gpuDedicatedBytes, qint64(0));
    QCOMPARE(snapshot.gpuAvailableBytes, qint64(0));
    QCOMPARE(snapshot.gpuBudgetBytes, qint64(0));
    QCOMPARE(snapshot.gpuUsageBytes, qint64(0));
  }
  context.doneCurrent();
}

#ifdef Q_OS_LINUX
namespace {
const QByteArray memoryInfo =
    "MemTotal:       8192 kB\nMemFree: 12 kB\nMemAvailable: 4096 kB\n"
    "CommitLimit:    6144 kB\nCommitted_AS:   5120 kB\n";

bool writeCounter(const QString &path, const QByteArray &value) {
  QFile file(path);
  return file.open(QIODevice::WriteOnly) && file.write(value) == value.size();
}
} // namespace

void SystemResourceProbeTests::linuxAvailableAndStrictCommit() {
  for (const auto mode : {"0\n", "1\n", "2\n"}) {
    const auto sample = gsw::detail::linuxMemory(memoryInfo, mode, "0::/\n", {});
    QVERIFY(sample.systemMemoryKnown);
    QCOMPARE(sample.physicalTotalBytes, 8192 * 1024);
    QCOMPARE(sample.physicalAvailableBytes, 4096 * 1024);
    QCOMPARE(sample.commitAvailableBytes, (*mode == '2' ? 1024 : 4096) * 1024);
  }
  const auto over = QByteArray(memoryInfo).replace("5120", "7168");
  QCOMPARE(gsw::detail::linuxMemory(over, "0", {}, {}).commitAvailableBytes, 4096 * 1024);
  const auto strict = gsw::detail::linuxMemory(over, "2", {}, {});
  QVERIFY(strict.systemMemoryKnown);
  QCOMPARE(strict.commitAvailableBytes, 0);
  const auto zero = gsw::detail::linuxMemory(
      "MemTotal: 8192 kB\nMemAvailable: 0 kB\n", "1", {}, {});
  QVERIFY(zero.systemMemoryKnown);
  QCOMPARE(zero.physicalAvailableBytes, 0);
}

void SystemResourceProbeTests::linuxRejectsInvalidMeasurements() {
  for (const auto *bad : {"MemTotal: 8192 kB\nMemFree: 12 kB\n",
                          "MemTotal: 8192 kB\nMemAvailable: -1 kB\n",
                          "MemTotal: 8192 kB\nMemAvailable: 8193 kB\n",
                          "MemTotal: 8192 kB\nMemAvailable: 1024 B\n",
                          "MemTotal: 9007199254740992 kB\nMemAvailable: 0 kB\n"}) {
    QVERIFY(!gsw::detail::linuxMemory(bad, "0", {}, {}).systemMemoryKnown);
  }
  QVERIFY(!gsw::detail::linuxMemory(memoryInfo, "3", {}, {}).systemMemoryKnown);
  QVERIFY(!gsw::detail::linuxMemory(
      "MemTotal: 8192 kB\nMemAvailable: 512 kB\n", "2", {}, {}).systemMemoryKnown);
}

void SystemResourceProbeTests::linuxUnifiedLimitsAndAncestors() {
  QTemporaryDir dir;
  QVERIFY(dir.isValid());
  const QString mount = dir.filePath("memory test");
  const QString child = mount + "/leaf:1";
  QVERIFY(QDir().mkpath(child));
  const QByteArray mounts = "34 21 0:28 /pool " +
      QFile::encodeName(mount).replace(" ", "\\040") + " rw - cgroup2 cgroup rw\n";
  const auto read = [&] {
    return gsw::detail::linuxMemory(memoryInfo, "0", "0::/pool/leaf:1\n", mounts);
  };
  QVERIFY(writeCounter(mount + "/memory.max", "2097152\n"));
  QVERIFY(writeCounter(mount + "/memory.current", "1572864\n"));
  QVERIFY(writeCounter(child + "/memory.max", "max\n"));
  auto sample = read();
  QVERIFY(sample.systemMemoryKnown);
  QCOMPARE(sample.physicalAvailableBytes, 524288);
  QVERIFY(writeCounter(child + "/memory.max", "1048576"));
  QVERIFY(!read().systemMemoryKnown); // Finite limit without a usage sample.
  QVERIFY(writeCounter(child + "/memory.current", "1048577"));
  sample = read();
  QVERIFY(sample.systemMemoryKnown);
  QCOMPARE(sample.physicalAvailableBytes, 0);
  QCOMPARE(sample.commitAvailableBytes, 0);
  QVERIFY(writeCounter(child + "/memory.current", "1048560"));
  QCOMPARE(read().physicalAvailableBytes, 16);
  QVERIFY(writeCounter(child + "/memory.current", "broken"));
  QVERIFY(!read().systemMemoryKnown);
  QVERIFY(!gsw::detail::linuxMemory(memoryInfo, "0", "0::/pool/../leaf:1", mounts)
               .systemMemoryKnown);
}

void SystemResourceProbeTests::linuxLegacyMemoryController() {
  QTemporaryDir dir;
  QVERIFY(dir.isValid());
  QVERIFY(QDir().mkpath(dir.filePath("group")));
  const QByteArray mounts = "9 8 0:7 / " + QFile::encodeName(dir.path()) +
                            " rw - cgroup cgroup rw,memory\n";
  QVERIFY(writeCounter(dir.filePath("group/memory.limit_in_bytes"), "2097152"));
  QVERIFY(writeCounter(dir.filePath("group/memory.usage_in_bytes"), "131072"));
  const auto sample = gsw::detail::linuxMemory(
      memoryInfo, "2", "4:cpu:/other\n5:memory:/group\n0::/\n", mounts);
  QVERIFY(sample.systemMemoryKnown);
  QCOMPARE(sample.physicalAvailableBytes, 1966080);
  QCOMPARE(sample.commitAvailableBytes, 1048576);
}

void SystemResourceProbeTests::linuxSubtreeMountDoesNotHideParentLimit() {
  QTemporaryDir dir;
  QVERIFY(dir.isValid());
  QVERIFY(QDir().mkpath(dir.filePath("job/step")));
  const auto root = QFile::encodeName(dir.path());
  const QByteArray mounts = "31 20 0:11 /job " + root + "/job rw - cgroup2 cgroup rw\n"
                            "32 20 0:11 / " + root + " rw - cgroup2 cgroup rw\n";
  QVERIFY(writeCounter(dir.filePath("job/step/memory.max"), "max"));
  QVERIFY(writeCounter(dir.filePath("memory.max"), "1048576"));
  QVERIFY(writeCounter(dir.filePath("memory.current"), "1048576"));
  const auto sample = gsw::detail::linuxMemory(memoryInfo, "0", "0::/job/step", mounts);
  QVERIFY(sample.systemMemoryKnown);
  QCOMPARE(sample.physicalAvailableBytes, 0);
  QVERIFY(!gsw::detail::linuxMemory(memoryInfo, "1", "0::/job/step", {}).systemMemoryKnown);
}
#endif

QTEST_MAIN(SystemResourceProbeTests)
#include "SystemResourceProbeTests.moc"
