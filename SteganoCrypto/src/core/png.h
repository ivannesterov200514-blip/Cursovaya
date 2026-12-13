#pragma once
#include "stego_stream.h"
#include <QImage>
#include <filesystem>
#include <ostream>

using namespace std;

bool is_png(const filesystem::path& path);
QImage read_png(const filesystem::path& path);
void write_png(const QImage& image, ostream& output);

class PngPixels : public ImagePixels {
private:
    unsigned char* data;
    size_t row_size;
    size_t position = 0;

public:
    explicit PngPixels(QImage& image);

    PixelPair next_pair() override;
};
