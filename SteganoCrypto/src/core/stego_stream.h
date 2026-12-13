#pragma once
#include <cstddef>
#include <cstdint>

struct PixelPair {
    uint8_t* first;
    uint8_t* second;
};

class ImagePixels {
public:
    virtual ~ImagePixels() = default;
    virtual PixelPair next_pair() = 0;
};
