#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace hn {

namespace fs = std::filesystem;

std::string toUtf8(const std::wstring& w);
std::wstring toWide(const std::string& s);
std::string pathUtf8(const fs::path& p);
std::string lower(std::string s);
bool iequals(const std::string& a, const std::string& b);
std::string trim(const std::string& s);

std::optional<std::string> readFile(const fs::path& p);
// Writes to a temp file then renames, so a crash never leaves half a file.
bool writeFileAtomic(const fs::path& p, const std::string& data);

fs::path appDataDir();  // %AppData%\HNModManager, created on demand

// Shell helpers. All paths/urls are UTF-8.
void openUrl(const std::string& url);
void openFolder(const fs::path& dir);
void copyToClipboard(const std::string& text);
// Moves a file or folder to the Recycle Bin (it can be restored).
bool moveToRecycleBin(const fs::path& p);

// Native pickers; empty result when cancelled.
std::optional<fs::path> pickFolder(void* owner, const std::wstring& title);
std::vector<fs::path> pickFiles(void* owner, const std::wstring& title, const std::wstring& filterName,
                                const std::wstring& pattern);

bool isProcessRunning(const std::wstring& exeName);

}  // namespace hn
