// QtCore-only attribution and whitespace parity. End-to-end timings use the real loader separately.
#include <QByteArrayView>
#include <QFile>
#include <QList>
#include <QElapsedTimer>
#include <cstdio>
#include <ctime>
int main(int argc, char **argv) {
  if (argc != 2) return 2;
  for (int i = 0; i != 65536; ++i) {
    const QByteArray line = QByteArray(" \v") + char(i >> 8) + char(i) + "\t\f\r\n";
    if (line.trimmed().isEmpty() != QByteArrayView(line).trimmed().isEmpty()) return 3;
  }
  QFile file(QString::fromLocal8Bit(argv[1]));
  if (!file.open(QIODevice::ReadOnly) || file.size() > 12 * 1024 * 1024) return 4;
  while (!file.atEnd() && file.readLine().trimmed() != "end_header") {}
  QList<QByteArray> lines;
  int separate = 0, expected = 0;
  while (!file.atEnd()) {
    const QByteArray line = file.readLine();
    const auto owned = line.trimmed();
    const auto view = QByteArrayView(line).trimmed();
    if (owned.isEmpty() != view.isEmpty()) return 5;
    if (!view.isEmpty()) {
      ++expected;
      if (owned.constData() != view.data()) ++separate;
    }
    lines.append(line);
  }
  std::printf("{\"pairsChecked\":65536,\"lines\":%lld,\"nonempty\":%d,\"separateTrimStorage\":%d,\"runs\":[",
              (long long)lines.size(), expected, separate);
  for (int trial = 0; trial < 4; ++trial) {
    const bool borrowed = trial == 1 || trial == 2;
    int count = 0;
    QElapsedTimer timer;
    const auto cpu = std::clock();
    timer.start();
    for (const auto &line : std::as_const(lines))
      count += !(borrowed ? QByteArrayView(line).trimmed().isEmpty() : line.trimmed().isEmpty());
    const auto elapsed = timer.nsecsElapsed();
    const auto ticks = std::clock() - cpu;
    if (count != expected) return 6;
    std::printf("%s{\"view\":%d,\"cpuMs\":%.4f,\"wallMs\":%.4f}",
                trial ? "," : "", int(borrowed), 1000.0*ticks/CLOCKS_PER_SEC, elapsed/1e6);
  }
  std::puts("]}");
}
