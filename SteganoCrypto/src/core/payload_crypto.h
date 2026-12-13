#pragma once
#include <openssl/evp.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

using namespace std;

struct CipherParameters {
    array<unsigned char, 16> salt{};
    array<unsigned char, 12> nonce{};
};

using CipherTag = array<unsigned char, 16>;
using PayloadSignature = array<uint8_t, 4>;

CipherParameters new_cipher_parameters();

class PayloadCipher {
private:
    struct ContextDeleter {
        void operator()(EVP_CIPHER_CTX* context) const;
    };

    unique_ptr<EVP_CIPHER_CTX, ContextDeleter> context;

public:
    PayloadCipher(bool encrypt, const string& password, const CipherParameters& params,
                  const PayloadSignature& signature, uint32_t length);
    void update(char* buffer, size_t count);
    CipherTag finish_encryption();
    void finish_decryption(CipherTag tag);
};
