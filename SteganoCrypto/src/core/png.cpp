#include "png.h"
#include <QImageReader>
#include <QIODevice>
#include <stdexcept>
#include <utility>

using namespace std;
namespace fs = filesystem;

bool is_png(const fs::path& path) {
    return QString::fromStdString(path.extension().string()).compare(".png", Qt::CaseInsensitive) == 0;
}

QImage read_png(const fs::path& path) {
    QImageReader reader(QString::fromStdString(path.u8string()), "png");
    QImage image = reader.read();
    if (image.isNull())
        throw runtime_error("Не удалось прочитать PNG: " + reader.errorString().toStdString());

    image = move(image).convertToFormat(QImage::Format_RGBA8888);
    if (image.isNull())
        throw runtime_error("Не хватает памяти для обработки PNG");
    return image;
}

class PngOutput : public QIODevice {
private:
    ostream& stream;

public:
    explicit PngOutput(ostream& stream) : stream(stream) { open(WriteOnly); }
    bool isSequential() const override { return true; }

protected:
    qint64 readData(char*, qint64) override { return -1; }
    qint64 writeData(const char* data, qint64 size) override {
        return stream.write(data, size) ? size : -1;
    }
};

void write_png(const QImage& image, ostream& output) {
    PngOutput device(output);
    if (!image.save(&device, "PNG"))
        throw runtime_error("Не удалось сохранить PNG");
}

PngPixels::PngPixels(QImage& image) : data(image.bits()), row_size(image.bytesPerLine()) {}

PixelPair PngPixels::next_pair() {
    if (position % row_size == row_size - 4)
        position += 4; // Пропускаем последний пиксель нечётной строки.
    auto* pair = data + position;
    position += 8;
    return {pair, pair + 4};
}
