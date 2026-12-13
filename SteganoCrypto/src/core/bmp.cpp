#include "bmp.h"
#include "files.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <stdexcept>

using namespace std;

static uint32_t read_le(const array<unsigned char, 54>& bytes, size_t offset, int count) {
    uint32_t value = 0;
    for (int i = 0; i < count; i++) {
        uint32_t byte = bytes[offset + i];
        value |= byte << (8 * i);
    }
    return value;
}

Bmp read_bmp(istream& file) {
    if (!file)
        throw runtime_error("Не удалось открыть BMP");
    file.seekg(0, ios::end);
    streamoff length = file.tellg();
    if (length > static_cast<streamoff>(numeric_limits<uint32_t>::max()))
        throw runtime_error("Размер BMP превышает предел формата: 4 ГиБ минус 1 байт");

    array<unsigned char, 54> bytes{};
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), bytes.size()) ||
        bytes[0] != 'B' || bytes[1] != 'M')
        throw runtime_error("Неверный заголовок BMP");

    uint32_t file_size = read_le(bytes, 2, 4);
    uint32_t offset = read_le(bytes, 10, 4);
    uint32_t dib_size = read_le(bytes, 14, 4);
    if (file_size != length || dib_size < 40 || offset < 14 ||
        offset > file_size || dib_size > offset - 14)
        throw runtime_error("Неверный размер или смещение данных BMP");

    if (read_le(bytes, 26, 2) != 1 || read_le(bytes, 28, 2) != 24 ||
        read_le(bytes, 30, 4) != 0)
        throw runtime_error("Поддерживается только 24-битный BMP без сжатия");

    uint32_t width = read_le(bytes, 18, 4);
    uint32_t raw_height = read_le(bytes, 22, 4);
    if (width == 0 || width > 0x7fffffffu || raw_height == 0)
        throw runtime_error("Недопустимый размер изображения");

    bool top_down = raw_height > 0x7fffffffu;
    uint32_t height = raw_height;
    if (top_down)
        height = 0u - raw_height;
    uint64_t row_bytes = static_cast<uint64_t>(width) * 3;
    uint64_t row_stride = (row_bytes + 3) / 4 * 4;
    if (row_stride > (file_size - offset) / height)
        throw runtime_error("Пиксельные данные BMP обрезаны или размеры неверны");

    return {width, height, top_down, file_size, offset, row_bytes, row_stride};
}

static void read_block(istream& input, char* data, size_t count) {
    if (!input.read(data, static_cast<streamsize>(count)))
        throw runtime_error("Ошибка чтения BMP");
}

static void copy_bytes(istream& input, ostream& output, uint64_t length) {
    array<char, 64 * 1024> buffer;
    while (length != 0) {
        const size_t count = static_cast<size_t>(min<uint64_t>(length, buffer.size()));
        read_block(input, buffer.data(), count);
        write_block(output, buffer.data(), count);
        length -= count;
    }
}

BmpPixels::BmpPixels(istream& input, const Bmp& bmp, ostream* output)
    : input(input), bmp(bmp), output(output), remaining(bmp.file_size - bmp.pixel_offset),
      padding(bmp.row_stride - bmp.row_bytes), channels_left(bmp.row_bytes) {
    if (output) {
        input.seekg(0);
        copy_bytes(input, *output, bmp.pixel_offset);
    }
    input.clear();
    input.seekg(static_cast<streamoff>(bmp.pixel_offset));
}

PixelPair BmpPixels::next_pair() {
    if (channels_left < 6) {
        take_bytes(static_cast<size_t>(channels_left + padding));
        channels_left = bmp.row_bytes;
    }
    channels_left -= 6;
    auto* pair = reinterpret_cast<uint8_t*>(take_bytes(6));
    return {pair, pair + 3};
}

void BmpPixels::copy_remaining() {
    write_block(*output, buffer.data(), loaded);
    copy_bytes(input, *output, remaining);
    if (input.peek() != char_traits<char>::eof() || input.bad())
        throw runtime_error("BMP изменился или недоступен для чтения");
}

char* BmpPixels::take_bytes(size_t count) {
    // Переносим начало пары, если она попала на границу блока.
    if (loaded - position < count) {
        if (output && position != 0)
            write_block(*output, buffer.data(), position);
        const size_t unused = loaded - position;
        memmove(buffer.data(), buffer.data() + position, unused);
        const size_t read = static_cast<size_t>(min<uint64_t>(remaining, buffer.size() - unused));
        read_block(input, buffer.data() + unused, read);
        loaded = unused + read;
        remaining -= read;
        position = 0;
        if (loaded < count)
            throw runtime_error("Пиксельные данные BMP обрезаны");
    }
    char* start = buffer.data() + position;
    position += count;
    return start;
}
