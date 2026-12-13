#pragma once
#include "stego_stream.h"
#include <array>
#include <cstdint>
#include <istream>
#include <ostream>

using namespace std;

struct Bmp {
    uint32_t width;
    uint32_t height;
    bool top_down;
    uint64_t file_size;
    uint64_t pixel_offset;
    uint64_t row_bytes;
    uint64_t row_stride;
};

Bmp read_bmp(istream& file);

class BmpPixels : public ImagePixels {
private:
    char* take_bytes(size_t count);

    istream& input;
    Bmp bmp;
    ostream* output;
    uint64_t remaining;
    uint64_t padding;
    uint64_t channels_left;
    array<char, 64 * 1024> buffer;
    size_t position = 0;
    size_t loaded = 0;

public:
    BmpPixels(istream& input, const Bmp& bmp, ostream* output = nullptr);

    PixelPair next_pair() override;
    void copy_remaining();
};
