#include "pvd.h"
#include <algorithm>
#include <cstdlib>
#include <stdexcept>

using namespace std;

PvdRange pvd_range(uint8_t first, uint8_t second) {
    const int difference = abs(first - second);
    if (difference < 8)
        return {0, 3};
    if (difference < 16)
        return {8, 3};
    if (difference < 32)
        return {16, 4};
    if (difference < 64)
        return {32, 5};
    if (difference < 128)
        return {64, 6};
    return {128, 7};
}

uint8_t pvd_value(uint8_t first, uint8_t second, PvdRange range) {
    return static_cast<uint8_t>(abs(first - second) - range.lower);
}

void pvd_write(uint8_t& first, uint8_t& second, PvdRange range, uint8_t value) {
    const int magnitude = range.lower + value;
    const int difference = first > second ? -magnitude : magnitude;
    // Сохраняем новую разность даже у границ 0 и 255.
    const int adjusted = clamp((first + second - difference) / 2,
                               max(0, -difference), min(255, 255 - difference));
    first = static_cast<uint8_t>(adjusted);
    second = static_cast<uint8_t>(adjusted + difference);
}

PvdStream::PvdStream(ImagePixels& pixels, uint64_t pairs) : pixels(pixels), remaining(pairs) {}

void PvdStream::next_channel_pair() {
    if (remaining == 0)
        throw runtime_error("Данные не помещаются в изображение или скрытое сообщение обрезано");
    if (channel == 3) {
        group = pixels.next_pair();
        channel = 0;
    }
    first = group.first + channel;
    second = group.second + channel;
    channel++;
    range = pvd_range(*first, *second);
    remaining--;
}

void PvdStream::finish_pair() {
    pvd_write(*first, *second, range, value);
    pending = 0;
    value = 0;
}

void PvdStream::put(uint8_t byte) {
    // Собираем биты в число размером от трёх до семи битов для текущей пары.
    for (int shift = 7; shift >= 0; shift--) {
        if (pending == 0)
            next_channel_pair();
        value = static_cast<uint8_t>((value << 1) | ((byte >> shift) & 1u));
        pending++;
        if (pending == range.bits)
            finish_pair();
    }
}

void PvdStream::write(const uint8_t* bytes, size_t count) {
    for (size_t i = 0; i < count; i++)
        put(bytes[i]);
}

void PvdStream::finish() {
    if (pending != 0) {
        value <<= range.bits - pending;
        finish_pair();
    }
}

uint8_t PvdStream::get() {
    uint8_t result = 0;
    for (int i = 0; i < 8; i++) {
        if (pending == 0) {
            next_channel_pair();
            value = pvd_value(*first, *second, range);
            pending = range.bits;
        }
        pending--;
        result = static_cast<uint8_t>((result << 1) | ((value >> pending) & 1u));
    }
    return result;
}

uint64_t PvdStream::capacity() {
    uint64_t bits = 0;
    while (remaining > 0) {
        next_channel_pair();
        bits += range.bits;
    }
    return bits / 8;
}
