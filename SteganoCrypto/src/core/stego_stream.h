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

class StegoStream {
public:
    virtual ~StegoStream() = default;
    virtual void put(uint8_t byte) = 0;
    virtual uint8_t get() = 0;
    virtual void finish() = 0;

    void write(const uint8_t* bytes, size_t count) {
        for (size_t i = 0; i < count; i++)
            put(bytes[i]);
    }

    void read(uint8_t* bytes, size_t count) {
        for (size_t i = 0; i < count; i++)
            bytes[i] = get();
    }
};
