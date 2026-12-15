#include "stego.h"
#include "bmp.h"
#include "files.h"
#include "payload_crypto.h"
#include "pvd.h"
#include "png.h"
#include "wav.h"
#include <algorithm>
#include <array>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>

using namespace std;
namespace fs = filesystem;

static constexpr PayloadSignature PVD_PLAIN = {'P', 'V', 'D', '1'};
static constexpr PayloadSignature PVD_ENCRYPTED = {'P', 'V', 'D', '2'};
static constexpr size_t BLOCK_SIZE = 64 * 1024;
using Block = array<char, BLOCK_SIZE>;

static bool is_wav(const fs::path& carrier) {
    return QString::fromStdString(carrier.extension().string()).compare(".wav", Qt::CaseInsensitive) == 0;
}

static uint64_t pair_count(uint64_t width, uint64_t height) {
    return (width / 2) * height * 3;
}

static void check_capacity(uint64_t available, uint64_t length, bool encrypted) {
    const uint64_t header_size = STEGO_HEADER_SIZE + (encrypted ? STEGO_ENCRYPTION_OVERHEAD : 0);
    if (available < header_size)
        throw runtime_error("В носитель не помещается заголовок сообщения");
    if (length > available - header_size || length > numeric_limits<uint32_t>::max())
        throw runtime_error("Данные не помещаются в этот носитель");
}

static void embed_payload(StegoStream& stream, istream& payload, uint64_t length, const string& password) {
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

static uint64_t embed_data(const fs::path& carrier, istream& payload, uint64_t length,
                           const fs::path& output, const string& password) {
    FileWriter result(output);
    if (is_wav(carrier)) {
        ifstream input(carrier, ios::binary);
        const Wav wav = read_wav(input);
        check_capacity(wav.capacity(), length, !password.empty());
        WavStream stream(input, wav, &result.stream());
        embed_payload(stream, payload, length, password);
    } else if (is_png(carrier)) {
        auto png = read_png(carrier);
        const auto pairs = pair_count(png.width(), png.height());
        check_capacity(pairs * 7 / 8, length, !password.empty());
        PngPixels pixels(png);
        PvdStream stream(pixels, pairs);
        embed_payload(stream, payload, length, password);
        write_png(png, result.stream());
    } else {
        ifstream input(carrier, ios::binary);
        const Bmp bmp = read_bmp(input);
        const auto pairs = pair_count(bmp.width, bmp.height);
        check_capacity(pairs * 7 / 8, length, !password.empty());
        BmpPixels pixels(input, bmp, &result.stream());
        PvdStream stream(pixels, pairs);
        embed_payload(stream, payload, length, password);
        pixels.copy_remaining();
    }

    result.save(false);
    return length;
}

uint64_t hide_data(const fs::path& carrier, const fs::path& data_file, const fs::path& output, const string& password) {
    ifstream payload(data_file, ios::binary | ios::ate);
    if (!payload)
        throw runtime_error("Не удалось открыть файл данных");
    streamoff length = payload.tellg();
    if (length < 0)
        throw runtime_error("Не удалось определить размер файла данных");
    payload.seekg(0);
    if (!payload)
        throw runtime_error("Ошибка чтения файла данных");
    return embed_data(carrier, payload, static_cast<uint64_t>(length), output, password);
}

uint64_t hide_text(const fs::path& carrier, const string& text, const fs::path& output, const string& password) {
    istringstream payload(text);
    return embed_data(carrier, payload, text.size(), output, password);
}

static ExtractedData extract_payload(StegoStream& stream, uint64_t available, const fs::path& output,
                                     size_t preview_limit, const string& password) {
    PayloadSignature signature{};
    if (available < signature.size())
        throw runtime_error("Носитель слишком мал для заголовка сообщения");
    stream.read(signature.data(), signature.size());
    const bool encrypted = signature == PVD_ENCRYPTED;
    if (!encrypted && signature != PVD_PLAIN)
        throw runtime_error("В носителе не найдена метка скрытых данных");
    if (!encrypted && !password.empty())
        throw runtime_error("Для данных без шифрования оставьте поле пароля пустым");

    const uint64_t header_size = STEGO_HEADER_SIZE + (encrypted ? STEGO_ENCRYPTION_OVERHEAD : 0);
    if (available < header_size)
        throw runtime_error("Носитель слишком мал для заголовка сообщения");
    uint32_t length = 0;
    for (int i = 0; i < 4; i++)
        length |= static_cast<uint32_t>(stream.get()) << (i * 8);
    if (length > available - header_size)
        throw runtime_error("Длина скрытых данных превышает вместимость носителя");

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

static ExtractedData extract_image(ImagePixels& pixels, uint64_t pairs, const fs::path& output,
                                   size_t preview_limit, const string& password) {
    if (pairs * 3 / 8 < PayloadSignature{}.size())
        throw runtime_error("Изображение слишком мало для заголовка сообщения");
    PvdStream stream(pixels, pairs);
    return extract_payload(stream, pairs * 7 / 8, output, preview_limit, password);
}

ExtractedData extract_data(const fs::path& carrier, const fs::path& output, size_t preview_limit, const string& password) {
    if (is_png(carrier)) {
        auto png = read_png(carrier);
        PngPixels pixels(png);
        return extract_image(pixels, pair_count(png.width(), png.height()), output, preview_limit, password);
    }

    ifstream input(carrier, ios::binary);
    if (is_wav(carrier)) {
        const Wav wav = read_wav(input);
        WavStream stream(input, wav);
        return extract_payload(stream, wav.capacity(), output, preview_limit, password);
    }

    const Bmp bmp = read_bmp(input);
    BmpPixels pixels(input, bmp);
    return extract_image(pixels, pair_count(bmp.width, bmp.height), output, preview_limit, password);
}

optional<uint64_t> carrier_capacity(const fs::path& carrier) {
    uint64_t bytes;
    if (is_png(carrier)) {
        auto png = read_png(carrier);
        PngPixels pixels(png);
        PvdStream stream(pixels, pair_count(png.width(), png.height()));
        bytes = stream.capacity();
    } else {
        ifstream input(carrier, ios::binary);
        if (is_wav(carrier)) {
            bytes = read_wav(input).capacity();
        } else {
            const Bmp bmp = read_bmp(input);
            BmpPixels pixels(input, bmp);
            PvdStream stream(pixels, pair_count(bmp.width, bmp.height));
            bytes = stream.capacity();
        }
    }
    if (bytes < STEGO_HEADER_SIZE)
        return nullopt;
    return bytes - STEGO_HEADER_SIZE;
}
