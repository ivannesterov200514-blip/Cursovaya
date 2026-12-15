#include "auth.h"
#include "files.h"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <array>
#include <stdexcept>

using namespace std;

namespace fs = filesystem;

static fs::path account_file = "passwords/account.bin";
static const string SIGNATURE = "STGAUTH1";
static const uint32_t ITERATIONS = 600000;
using Salt = array<unsigned char, 16>;
using Hash = array<unsigned char, 32>;
static const size_t ACCOUNT_SIZE = 8 + sizeof(uint32_t) + sizeof(Salt) + sizeof(Hash);

void prepare_account(const fs::path& folder) {
    fs::create_directories(folder);
    if (!fs::is_directory(fs::symlink_status(folder)))
        throw runtime_error("Папка passwords недоступна");

    fs::permissions(folder, fs::perms::owner_all);
    account_file = folder / "account.bin";

    const fs::path old_file = "account.bin";
    if (account_exists() || !file_exists(old_file))
        return;

    ifstream input(old_file, ios::binary);
    array<char, ACCOUNT_SIZE> data;
    if (!input.read(data.data(), data.size()) || input.peek() != char_traits<char>::eof() || input.bad())
        throw runtime_error("Не удалось прочитать прежние учётные данные");

    FileWriter output(account_file);
    write_block(output.stream(), data.data(), data.size());
    output.save(false);
}

bool account_exists() {
    return file_exists(account_file);
}

bool valid_password(const string& password) {
    return password.size() >= 8 && password.size() <= 128 && password.find_first_not_of(' ') != string::npos;
}

static Hash password_hash(const string& password, const Salt& salt, uint32_t iterations) {
    Hash hash{};
    if (PKCS5_PBKDF2_HMAC(password.data(), static_cast<int>(password.size()), salt.data(), static_cast<int>(salt.size()), static_cast<int>(iterations),
        EVP_sha256(), static_cast<int>(hash.size()), hash.data()) != 1) throw runtime_error("Не удалось выполнить проверку пароля");
    return hash;
}

void register_account(const string& password) {
    if (account_exists())
        throw runtime_error("Пароль уже настроен");
    if (!valid_password(password))
        throw runtime_error("Введите пароль длиной от 8 до 128 байт");

    Salt salt{};
    if (RAND_bytes(salt.data(), static_cast<int>(salt.size())) != 1)
        throw runtime_error("Не удалось настроить учётные данные");

    const Hash hash = password_hash(password, salt, ITERATIONS);

    FileWriter output(account_file);
    ofstream& file = output.stream();
    file << SIGNATURE;
    write_number(file, ITERATIONS);

    file.write(reinterpret_cast<const char*>(salt.data()), salt.size());
    file.write(reinterpret_cast<const char*>(hash.data()), hash.size());
    output.save();
}

bool check_password(const string& password) {
    ifstream file(account_file, ios::binary);
    string signature(SIGNATURE.size(), '\0');
    file.read(signature.data(), signature.size());

    if (!file || signature != SIGNATURE)
        throw runtime_error("Не удалось прочитать учётные данные");
    uint32_t iterations;

    try {
        iterations = read_number(file);
    } catch (const runtime_error&) {
        throw runtime_error("Не удалось прочитать учётные данные");
    }

    Salt salt{};
    Hash saved{};
    file.read(reinterpret_cast<char*>(salt.data()), salt.size());
    file.read(reinterpret_cast<char*>(saved.data()), saved.size());

    if (!file || file.peek() != char_traits<char>::eof() || file.bad() || iterations != ITERATIONS)
        throw runtime_error("Не удалось прочитать учётные данные");

    if (!valid_password(password))
        return false;
    
    const Hash current = password_hash(password, salt, iterations);
    return CRYPTO_memcmp(current.data(), saved.data(), current.size()) == 0;
}