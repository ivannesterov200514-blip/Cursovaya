#include "stego.h"
#include "bmp.h"
#include "files.h"
#include "payload_crypto.h"
#include "pvd.h"
#include <QImage>
#include <QImageReader>
#include <QIODevice>
#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>

using namespace std;
namespace fs = filesystem;

static constexpr PayloadSignature LSB_PLAIN = {'S', 'T', 'G', '1'};
static constexpr PayloadSignature LSB_ENCRYPTED = {'S', 'T', 'G', '2'};
static constexpr PayloadSignature PVD_PLAIN = {'P', 'V', 'D', '1'};
static constexpr PayloadSignature PVD_ENCRYPTED = {'P', 'V', 'D', '2'};
static constexpr size_t BLOCK_SIZE = 64 * 1024;
using Block = array<char, BLOCK_SIZE>;

static void read_block(istream& input, char* data, size_t count) {
    if (!input.read(data, static_cast<streamsize>(count)))
        throw runtime_error("Ошибка чтения BMP");
}

static void write_block(ostream& output, const char* data, size_t count) {
    if (!output.write(data, static_cast<streamsize>(count)))
        throw runtime_error("Ошибка записи результата. Проверьте доступное место на диске");
}

static void copy_bytes(istream& input, ostream& output, uint64_t length) {
    Block buffer;
    while (length != 0) {
        size_t count = static_cast<size_t>(min<uint64_t>(length, buffer.size()));
        read_block(input, buffer.data(), count);
        write_block(output, buffer.data(), count);
        length -= count;
    }
}

class BmpPixels : public ImagePixels {
public:
    BmpPixels(istream& input, const Bmp& bmp, ostream* output = nullptr)
        : input(input), bmp(bmp), output(output), padding(bmp.row_stride - bmp.row_bytes) {
        rewind();
    }

    void rewind() override {
        input.clear();
        input.seekg(static_cast<streamoff>(bmp.pixel_offset));
        remaining = bmp.file_size - bmp.pixel_offset;
        channels_left = bmp.row_bytes;
        position = 0;
        loaded = 0;
    }

    uint8_t next_channel() override {
        if (channels_left == 0) {
            take_bytes(static_cast<size_t>(padding));
            channels_left = bmp.row_bytes;
        }
        channels_left--;
        return static_cast<uint8_t>(*take_bytes(1));
    }

    PixelPair next_pair() override {
        if (channels_left < 6) {
            take_bytes(static_cast<size_t>(channels_left + padding));
            channels_left = bmp.row_bytes;
        }
        channels_left -= 6;
        auto* pair = reinterpret_cast<uint8_t*>(take_bytes(6));
        return {pair, pair + 3};
    }

    void copy_remaining() {
        write_block(*output, buffer.data(), loaded);
        copy_bytes(input, *output, remaining);
    }

private:
    char* take_bytes(size_t count) {
        // Если пара пересекает границу блока, переносим её начало в новый блок.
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

    istream& input;
    const Bmp& bmp;
    ostream* output;
    uint64_t remaining;
    uint64_t padding;
    uint64_t channels_left;
    Block buffer;
    size_t position = 0;
    size_t loaded = 0;
};

class PngPixels : public ImagePixels {
public:
    explicit PngPixels(QImage& image) : data(image.bits()), row_size(image.bytesPerLine()) {}

    void rewind() override {
        position = 0;
    }

    uint8_t next_channel() override {
        uint8_t channel = data[position++];
        if (position % 4 == 3)
            position++; // Пропускаем альфа-канал.
        return channel;
    }

    PixelPair next_pair() override {
        if (position % row_size == row_size - 4)
            position += 4;
        auto* pair = data + position;
        position += 8;
        return {pair, pair + 4};
    }

private:
    unsigned char* data;
    size_t row_size;
    size_t position = 0;
};

class PngOutput : public QIODevice {
public:
    explicit PngOutput(ostream& stream) : stream(stream) { open(WriteOnly); }
    bool isSequential() const override { return true; }

protected:
    qint64 readData(char*, qint64) override { return -1; }
    qint64 writeData(const char* data, qint64 size) override {
        return stream.write(data, size) ? size : -1;
    }

private:
    ostream& stream;
};

static bool is_png(const fs::path& path) {
    return QString::fromStdString(path.extension().string()).compare(".png", Qt::CaseInsensitive) == 0;
}

static QImage read_png(const fs::path& path) {
    QImageReader reader(QString::fromStdString(path.u8string()), "png");
    QImage image = reader.read();
    if (image.isNull())
        throw runtime_error("Не удалось прочитать PNG: " + reader.errorString().toStdString());
    // У RGBA8888 четыре последовательных байта на пиксель без выравнивания строк.
    image = move(image).convertToFormat(QImage::Format_RGBA8888);
    if (image.isNull())
        throw runtime_error("Не хватает памяти для обработки PNG");
    return image;
}

class LsbReader : public MessageReader {
public:
    explicit LsbReader(ImagePixels& pixels) : pixels(pixels) {}

    uint8_t get() override {
        uint8_t value = 0;
        for (int i = 0; i < 8; i++) {
            const auto color = static_cast<uint8_t>(pixels.next_channel());
            value = static_cast<uint8_t>((value << 1) | (color & 1u));
        }
        return value;
    }

private:
    ImagePixels& pixels;
};

static uint64_t pair_count(uint64_t width, uint64_t height) {
    return (width / 2) * height * 3;
}

static void check_capacity(uint64_t available, uint64_t length, bool encrypted) {
    const uint64_t header_size = STEGO_HEADER_SIZE + (encrypted ? STEGO_ENCRYPTION_OVERHEAD : 0);
    if (available < header_size)
        throw runtime_error("В изображение не помещается заголовок сообщения");
    if (length > available - header_size || length > numeric_limits<uint32_t>::max())
        throw runtime_error("Данные не помещаются в это изображение");
}

static void embed_payload(PvdStream& stream, istream& payload, uint64_t length, const string& password) {
    const bool encrypted = !password.empty();
    const auto& signature = encrypted ? PVD_ENCRYPTED : PVD_PLAIN;
    stream.write(signature.data(), signature.size());
    for (int i = 0; i < 4; i++)
        stream.put(static_cast<uint8_t>(length >> (i * 8)));

    optional<PayloadCipher> cipher;
    if (encrypted) {
        const auto params = new_cipher_parameters();
        cipher.emplace(true, password, params, signature, static_cast<uint32_t>(length));
        stream.write(params.salt.data(), params.salt.size());
        stream.write(params.nonce.data(), params.nonce.size());
    }

    Block buffer;
    uint64_t remaining = length;
    while (remaining > 0) {
        size_t count = static_cast<size_t>(min<uint64_t>(remaining, buffer.size()));
        if (!payload.read(buffer.data(), static_cast<streamsize>(count)))
            throw runtime_error("Ошибка чтения файла данных");
        if (cipher)
            cipher->update(buffer.data(), count);
        for (size_t i = 0; i < count; i++)
            stream.put(static_cast<uint8_t>(buffer[i]));
        remaining -= count;
    }
    if (payload.peek() != char_traits<char>::eof() || payload.bad())
        throw runtime_error("Файл данных изменился или недоступен для чтения");
    if (cipher) {
        const auto tag = cipher->finish_encryption();
        stream.write(tag.data(), tag.size());
    }
    stream.finish();
}

static uint64_t embed_data(const fs::path& image, istream& payload, uint64_t length,
                           const fs::path& output, const string& password) {
    FileWriter result(output);
    if (is_png(image)) {
        auto png = read_png(image);
        const auto pairs = pair_count(png.width(), png.height());
        check_capacity(pairs * 7 / 8, length, !password.empty());
        PngPixels pixels(png);
        PvdStream stream(pixels, pairs);
        embed_payload(stream, payload, length, password);
        PngOutput device(result.stream());
        if (!png.save(&device, "PNG"))
            throw runtime_error("Не удалось сохранить PNG");
    } else {
        ifstream input(image, ios::binary);
        const Bmp bmp = read_bmp(input);
        const auto pairs = pair_count(bmp.width, bmp.height);
        check_capacity(pairs * 7 / 8, length, !password.empty());
        input.seekg(0);
        copy_bytes(input, result.stream(), bmp.pixel_offset);
        BmpPixels pixels(input, bmp, &result.stream());
        PvdStream stream(pixels, pairs);
        embed_payload(stream, payload, length, password);
        pixels.copy_remaining();
        if (input.peek() != char_traits<char>::eof() || input.bad())
            throw runtime_error("BMP изменился или недоступен для чтения");
    }

    result.save(false);
    return length;
}

uint64_t hide_data(const fs::path& image, const fs::path& data_file, const fs::path& output, const string& password) {
    ifstream payload(data_file, ios::binary | ios::ate);
    if (!payload)
        throw runtime_error("Не удалось открыть файл данных");
    streamoff length = payload.tellg();
    if (length < 0)
        throw runtime_error("Не удалось определить размер файла данных");
    payload.seekg(0);
    if (!payload)
        throw runtime_error("Ошибка чтения файла данных");
    return embed_data(image, payload, static_cast<uint64_t>(length), output, password);
}

uint64_t hide_text(const fs::path& image, const string& text, const fs::path& output, const string& password) {
    istringstream payload(text);
    return embed_data(image, payload, text.size(), output, password);
}

static ExtractedData extract_payload(MessageReader& stream, uint64_t available, const PayloadSignature& signature,
                                     const fs::path& output, size_t preview_limit, const string& password) {
    const bool encrypted = signature == LSB_ENCRYPTED || signature == PVD_ENCRYPTED;
    if (!encrypted && signature != LSB_PLAIN && signature != PVD_PLAIN)
        throw runtime_error("В изображении не найдена метка скрытых данных");
    if (!encrypted && !password.empty())
        throw runtime_error("Для данных без шифрования оставьте поле пароля пустым");

    const uint64_t header_size = STEGO_HEADER_SIZE + (encrypted ? STEGO_ENCRYPTION_OVERHEAD : 0);
    if (available < header_size)
        throw runtime_error("Изображение слишком мало для заголовка сообщения");
    uint32_t length = 0;
    for (int i = 0; i < 4; i++)
        length |= static_cast<uint32_t>(stream.get()) << (i * 8);
    if (length > available - header_size)
        throw runtime_error("Длина скрытых данных превышает вместимость изображения");

    optional<PayloadCipher> cipher;
    if (encrypted) {
        if (password.empty())
            throw runtime_error("Данные зашифрованы. Введите пароль для извлечения");
        CipherParameters params;
        stream.read(params.salt.data(), params.salt.size());
        stream.read(params.nonce.data(), params.nonce.size());
        cipher.emplace(false, password, params, signature, length);
    }

    FileWriter result(output);
    ExtractedData data{length, {}};
    uint64_t preview_size = min<uint64_t>(length, preview_limit);
    data.preview.reserve(static_cast<size_t>(preview_size));
    Block buffer;
    uint64_t written = 0;
    while (written < length) {
        size_t count = static_cast<size_t>(min<uint64_t>(length - written, buffer.size()));
        for (size_t i = 0; i < count; i++)
            buffer[i] = static_cast<char>(stream.get());
        if (cipher)
            cipher->update(buffer.data(), count);
        write_block(result.stream(), buffer.data(), count);
        if (written < preview_size) {
            size_t preview_count = static_cast<size_t>(min<uint64_t>(preview_size - written, count));
            data.preview.append(buffer.data(), preview_count);
        }
        written += count;
    }
    if (cipher) {
        CipherTag tag{};
        stream.read(tag.data(), tag.size());
        cipher->finish_decryption(tag);
    }
    result.save(false);
    return data;
}

static ExtractedData extract_image(ImagePixels& pixels, uint64_t pairs, uint64_t lsb_capacity,
                                   const fs::path& output, size_t preview_limit, const string& password) {
    PayloadSignature signature{};
    if (pairs * 3 / 8 >= signature.size()) {
        PvdStream stream(pixels, pairs);
        stream.read(signature.data(), signature.size());
        if (signature == PVD_PLAIN || signature == PVD_ENCRYPTED)
            return extract_payload(stream, pairs * 7 / 8, signature, output, preview_limit, password);
    }

    if (lsb_capacity < STEGO_HEADER_SIZE)
        throw runtime_error("Изображение слишком мало для заголовка сообщения");
    pixels.rewind();
    LsbReader stream(pixels);
    stream.read(signature.data(), signature.size());
    return extract_payload(stream, lsb_capacity, signature, output, preview_limit, password);
}

ExtractedData extract_data(const fs::path& image, const fs::path& output, size_t preview_limit, const string& password) {
    if (is_png(image)) {
        auto png = read_png(image);
        const auto channels = static_cast<uint64_t>(png.width()) * png.height() * 3;
        PngPixels pixels(png);
        return extract_image(pixels, pair_count(png.width(), png.height()), channels / 8, output, preview_limit, password);
    }

    ifstream input(image, ios::binary);
    const Bmp bmp = read_bmp(input);
    BmpPixels pixels(input, bmp);
    return extract_image(pixels, pair_count(bmp.width, bmp.height), available_bytes(bmp), output, preview_limit, password);
}

optional<uint64_t> image_capacity(const fs::path& image) {
    uint64_t bytes;
    if (is_png(image)) {
        auto png = read_png(image);
        PngPixels pixels(png);
        PvdStream stream(pixels, pair_count(png.width(), png.height()));
        bytes = stream.capacity();
    } else {
        ifstream input(image, ios::binary);
        const Bmp bmp = read_bmp(input);
        BmpPixels pixels(input, bmp);
        PvdStream stream(pixels, pair_count(bmp.width, bmp.height));
        bytes = stream.capacity();
    }
    if (bytes < STEGO_HEADER_SIZE)
        return nullopt;
    return bytes - STEGO_HEADER_SIZE;
}
