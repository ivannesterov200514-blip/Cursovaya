#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

using namespace std;

constexpr uint64_t STEGO_HEADER_SIZE = 8;
constexpr uint64_t STEGO_ENCRYPTION_OVERHEAD = 16 + 12 + 16;

struct ExtractedData {
    uint64_t size;
    string preview;
};

// nullopt означает, что заголовок не помещается.
optional<uint64_t> carrier_capacity(const filesystem::path& carrier);

uint64_t hide_data(const filesystem::path& carrier, const filesystem::path& data_file, const filesystem::path& output,
                   const string& password = "");
uint64_t hide_text(const filesystem::path& carrier, const string& text, const filesystem::path& output,
                   const string& password = "");
ExtractedData extract_data(const filesystem::path& carrier, const filesystem::path& output, size_t preview_limit = 0,
                           const string& password = "");
