#pragma once
#include "stego_stream.h"
#include <array>
#include <istream>
#include <ostream>

using namespace std;

struct Wav {
    uint32_t sample_rate;
    uint64_t data_offset;
    uint64_t data_size;
    uint64_t file_size;

    uint64_t capacity() const;
};

Wav read_wav(istream& input);

class WavStream : public StegoStream {
private:
    array<unsigned char, 16> read_samples();

    istream& input;
    ostream* output;
    Wav wav;
    uint64_t used = 0;

public:
    WavStream(istream& input, const Wav& wav, ostream* output = nullptr);

    void put(uint8_t byte) override;
    uint8_t get() override;
    void finish() override;
};
