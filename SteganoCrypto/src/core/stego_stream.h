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
    virtual uint8_t next_channel() = 0;
    virtual PixelPair next_pair() = 0;
    virtual void rewind() = 0;
};

class MessageReader {
public:
    virtual ~MessageReader() = default;
    virtual uint8_t get() = 0;

    void read(uint8_t* bytes, size_t count) {
        for (size_t i = 0; i < count; i++)
            bytes[i] = get();
    }
};
