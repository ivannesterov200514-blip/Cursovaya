#include "wav.h"
#include "files.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

using namespace std;

static uint32_t read_le(const unsigned char* bytes, int count) {
    uint32_t value = 0;
    for (int i = 0; i < count; i++)
        value |= static_cast<uint32_t>(bytes[i]) << (8 * i);
    return value;
}

static void read_bytes(istream& input, char* bytes, size_t count) {
    if (!input.read(bytes, static_cast<streamsize>(count)))
        throw runtime_error("Не удалось прочитать данные WAV");
}

static void copy_bytes(istream& input, ostream& output, uint64_t count) {
    array<char, 64 * 1024> buffer;
    while (count != 0) {
        size_t size = static_cast<size_t>(min<uint64_t>(count, buffer.size()));
        read_bytes(input, buffer.data(), size);
        write_block(output, buffer.data(), size);
        count -= size;
    }
}

uint64_t Wav::capacity() const {
    // Четыре пары 16-битных отсчётов хранят один байт.
    return data_size / 16;
}

Wav read_wav(istream& input) {
    if (!input)
        throw runtime_error("Не удалось открыть WAV");

    input.seekg(0, ios::end);
    streamoff length = input.tellg();
    if (length < 12)
        throw runtime_error("Неверный заголовок WAV");

    input.seekg(0);
    unsigned char header[12];
    read_bytes(input, reinterpret_cast<char*>(header), sizeof(header));
    if (memcmp(header, "RIFF", 4) != 0 || memcmp(header + 8, "WAVE", 4) != 0)
        throw runtime_error("Ожидается WAV с заголовком RIFF/WAVE");

    uint64_t end = uint64_t{read_le(header + 4, 4)} + 8;
    if (end < 12 || end > static_cast<uint64_t>(length))
        throw runtime_error("Размер WAV не совпадает с заголовком RIFF");

    Wav wav{0, 0, 0, static_cast<uint64_t>(length)};
    uint64_t offset = 12;
    while (offset < end) {
        if (end - offset < 8)
            throw runtime_error("Обрезан заголовок блока WAV");

        input.seekg(static_cast<streamoff>(offset));
        unsigned char chunk[8];
        read_bytes(input, reinterpret_cast<char*>(chunk), sizeof(chunk));
        uint64_t size = read_le(chunk + 4, 4);
        offset += 8;
        uint64_t padded = size + size % 2;
        if (padded > end - offset)
            throw runtime_error("Блок WAV выходит за границу файла");

        if (memcmp(chunk, "fmt ", 4) == 0) {
            if (size < 16 || wav.sample_rate != 0)
                throw runtime_error("Неверный блок формата WAV");
            unsigned char format[16];
            read_bytes(input, reinterpret_cast<char*>(format), sizeof(format));
            wav.sample_rate = read_le(format + 4, 4);
            if (read_le(format, 2) != 1 || read_le(format + 2, 2) != 1 ||
                read_le(format + 14, 2) != 16)
                throw runtime_error("Поддерживается WAV PCM, 16 бит, моно");
            if (wav.sample_rate == 0 || read_le(format + 12, 2) != 2 ||
                read_le(format + 8, 4) != uint64_t{wav.sample_rate} * 2)
                throw runtime_error("Некорректные параметры PCM в WAV");
        } else if (memcmp(chunk, "data", 4) == 0) {
            if (wav.data_offset != 0 || wav.sample_rate == 0 || size % 2 != 0)
                throw runtime_error("Неверный блок звуковых данных WAV");
            wav.data_offset = offset;
            wav.data_size = size;
        }
        offset += padded;
    }

    if (wav.data_offset == 0)
        throw runtime_error("В WAV отсутствует блок звуковых данных");
    return wav;
}

WavStream::WavStream(istream& input, const Wav& wav, ostream* output)
    : input(input), output(output), wav(wav) {
    if (output) {
        input.seekg(0);
        copy_bytes(input, *output, wav.data_offset);
    } else {
        input.seekg(static_cast<streamoff>(wav.data_offset));
    }
}

array<unsigned char, 16> WavStream::read_samples() {
    array<unsigned char, 16> samples;
    if (wav.data_size - used < samples.size())
        throw runtime_error("В WAV закончились пары отсчётов");
    read_bytes(input, reinterpret_cast<char*>(samples.data()), samples.size());
    used += samples.size();
    return samples;
}

static int read_sample(const unsigned char* bytes) {
    int value = static_cast<int>(read_le(bytes, 2));
    return value < 32768 ? value : value - 65536;
}

static void write_sample(unsigned char* bytes, int sample) {
    auto value = static_cast<uint16_t>(sample);
    bytes[0] = static_cast<unsigned char>(value);
    bytes[1] = static_cast<unsigned char>(value >> 8);
}

void WavStream::put(uint8_t byte) {
    auto samples = read_samples();
    for (size_t i = 0; i < samples.size(); i += 4) {
        int first = read_sample(samples.data() + i);
        int second = read_sample(samples.data() + i + 2);
        int distance = abs(second - first);
        int bits = (byte >> (6 - i / 2)) & 3;
        int target = distance - distance % 4 + bits;
        if (second < first)
            target = -target;

        // Сдвигаем первый отсчёт только у границы 16-битного диапазона.
        first = clamp(first, max(-32768, -32768 - target), min(32767, 32767 - target));
        write_sample(samples.data() + i, first);
        write_sample(samples.data() + i + 2, first + target);
    }
    write_block(*output, reinterpret_cast<const char*>(samples.data()), samples.size());
}

uint8_t WavStream::get() {
    auto samples = read_samples();
    uint8_t byte = 0;
    for (size_t i = 0; i < samples.size(); i += 4) {
        int first = read_sample(samples.data() + i);
        int second = read_sample(samples.data() + i + 2);
        byte = static_cast<uint8_t>((byte << 2) | (abs(second - first) % 4));
    }
    return byte;
}

void WavStream::finish() {
    copy_bytes(input, *output, wav.file_size - wav.data_offset - used);
    if (input.peek() != char_traits<char>::eof() || input.bad())
        throw runtime_error("WAV изменился или недоступен для чтения");
}
