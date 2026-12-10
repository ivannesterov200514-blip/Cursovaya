#include "payload_crypto.h"
#include "auth.h"
#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <algorithm>
#include <stdexcept>

CipherParameters new_cipher_parameters() {
    CipherParameters result;
    if (RAND_bytes(result.salt.data(), result.salt.size()) != 1 ||
        RAND_bytes(result.nonce.data(), result.nonce.size()) != 1)
        throw runtime_error("Не удалось создать параметры шифрования");
    return result;
}

void PayloadCipher::ContextDeleter::operator()(EVP_CIPHER_CTX* context) const {
    EVP_CIPHER_CTX_free(context);
}

PayloadCipher::PayloadCipher(bool encrypt, const string& password, const CipherParameters& params,
                             const PayloadSignature& signature, uint32_t length)
    : context(EVP_CIPHER_CTX_new()) {
    if (!valid_password(password))
        throw runtime_error("Введите пароль для данных длиной от 8 до 128 байт");
    if (!context)
        throw runtime_error("Не удалось создать контекст шифрования");

    array<unsigned char, 32> key{};
    int derived = PKCS5_PBKDF2_HMAC(password.data(), password.size(), params.salt.data(), params.salt.size(),
                                  600000, EVP_sha256(), key.size(), key.data());
    int initialized = derived == 1
        && EVP_CipherInit_ex(context.get(), EVP_aes_256_gcm(), nullptr, key.data(), params.nonce.data(), encrypt) == 1;
    OPENSSL_cleanse(key.data(), key.size());
    if (!initialized)
        throw runtime_error("Не удалось настроить шифрование данных");

    // Проверяем метку формата и длину вместе с зашифрованными данными.
    array<unsigned char, 8> header{};
    copy(signature.begin(), signature.end(), header.begin());
    for (size_t i = 0; i < 4; i++)
        header[4 + i] = static_cast<unsigned char>(length >> (i * 8));
    int ignored;
    if (EVP_CipherUpdate(context.get(), nullptr, &ignored, header.data(), header.size()) != 1)
        throw runtime_error("Не удалось обработать заголовок сообщения");
}

void PayloadCipher::update(char* buffer, size_t count) {
    auto* bytes = reinterpret_cast<unsigned char*>(buffer);
    int written;
    if (EVP_CipherUpdate(context.get(), bytes, &written, bytes, static_cast<int>(count)) != 1 ||
        written != static_cast<int>(count))
        throw runtime_error("Ошибка шифрования или расшифрования данных");
}

CipherTag PayloadCipher::finish_encryption() {
    CipherTag tag{};
    array<unsigned char, EVP_MAX_BLOCK_LENGTH> rest{};
    int written;
    if (EVP_EncryptFinal_ex(context.get(), rest.data(), &written) != 1 || written != 0 ||
        EVP_CIPHER_CTX_ctrl(context.get(), EVP_CTRL_GCM_GET_TAG, tag.size(), tag.data()) != 1)
        throw runtime_error("Не удалось сохранить контрольную метку");
    return tag;
}

void PayloadCipher::finish_decryption(CipherTag tag) {
    array<unsigned char, EVP_MAX_BLOCK_LENGTH> rest{};
    int written;
    if (EVP_CIPHER_CTX_ctrl(context.get(), EVP_CTRL_GCM_SET_TAG, tag.size(), tag.data()) != 1 ||
        EVP_DecryptFinal_ex(context.get(), rest.data(), &written) != 1 || written != 0)
        throw runtime_error("Неверный пароль для данных или повреждённое сообщение");
}
