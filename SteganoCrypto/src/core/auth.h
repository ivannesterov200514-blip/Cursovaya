#pragma once
#include <filesystem>
#include <string>

using namespace std;

void prepare_account(const filesystem::path& folder);
bool account_exists();
bool valid_password(const string& password);
void register_account(const string& password);
bool check_password(const string& password);