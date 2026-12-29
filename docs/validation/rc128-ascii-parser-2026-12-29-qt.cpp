// Compile as its own test translation unit with the candidate source directory first.
#include "SourceCropPly.cpp"
#include <cstdio>

int main() {
    using namespace gsw::crop;
    int spaces = 0;
    for (int i = 0; i < 256; ++i) {
        const QByteArray one(1, char(i));
        const bool space = one.simplified().isEmpty();
        if (space != rowSpace(char(i))) return 1;
        if (space) ++spaces;
        for (int j = 0; j < 256; ++j) {
            const auto row = QByteArray("a") + one + char(j) + 'b';
            const auto qt = row.simplified().split(' ');
            QVector<QByteArrayView> actual(qt.size());
            if (!splitRow(row, actual)) return 2;
            for (qsizetype k = 0; k < qt.size(); ++k)
                if (actual[k] != QByteArrayView(qt[k])) return 3;
        }
    }
    std::printf("bytes=256 spaces=%d adjacentPairs=65536\n", spaces);
    return spaces == 6 ? 0 : 4;
}
