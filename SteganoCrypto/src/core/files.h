#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

using namespace std;

class WorkspaceLock {
private:
    int handle;

public:
    WorkspaceLock();
    ~WorkspaceLock();
    WorkspaceLock(const WorkspaceLock&) = delete;
    WorkspaceLock& operator=(const WorkspaceLock&) = delete;
};

class FileWriter {
private:
    filesystem::path destination;
    filesystem::path temp_dir;
    ofstream file;

public:
    explicit FileWriter(const filesystem::path& path);
    ~FileWriter();
    FileWriter(const FileWriter&) = delete;
    FileWriter& operator=(const FileWriter&) = delete;

    ofstream& stream();
    void save(bool replace = true);
};

bool file_exists(const filesystem::path& path);
bool valid_file_name(const string& name);
filesystem::path user_file(const string& name, bool output);
void write_number(ostream& file, uint32_t value);
void write_block(ostream& output, const char* data, size_t count);
uint32_t read_number(istream& file);
