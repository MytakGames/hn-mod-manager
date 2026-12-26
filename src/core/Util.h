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

// Full paths of the running processes with this exe name. An empty path = running, but Windows does not
// let us read where from.
std::vector<fs::path> processPaths(const std::wstring& exeName);
// True when `p` is `dir` or lies below it (upper/lower case ignored, links resolved when they exist).
bool isInside(const fs::path& p, const fs::path& dir);

}  // namespace hn
