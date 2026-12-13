#pragma once
#include "stego_stream.h"

struct PvdRange {
    uint8_t lower;
    uint8_t bits;
};

PvdRange pvd_range(uint8_t first, uint8_t second);
uint8_t pvd_value(uint8_t first, uint8_t second, PvdRange range);
void pvd_write(uint8_t& first, uint8_t& second, PvdRange range, uint8_t value);

class PvdStream {
private:
    void next_channel_pair();
    void finish_pair();

    ImagePixels& pixels;
    uint64_t remaining;
    PixelPair group{};
    uint8_t* first = nullptr;
    uint8_t* second = nullptr;
    int channel = 3;
    PvdRange range{};
    int pending = 0;
    uint8_t value = 0;

public:
    PvdStream(ImagePixels& pixels, uint64_t pairs);
    void put(uint8_t byte);
    void write(const uint8_t* bytes, size_t count);
    void finish();
    uint8_t get();
    void read(uint8_t* bytes, size_t count);
    uint64_t capacity();
};
