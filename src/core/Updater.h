#pragma once

#include <optional>
#include <string>

#include "core/Mods.h"
#include "core/Util.h"

namespace hn {

// Self-update from the GitHub releases of the project.
// A release carries HNModManager.exe and HNModManager.exe.sha256 next to the zip.
constexpr const char* kRepoUrl = "https://github.com/MytakGames/hn-mod-manager";
constexpr const char* kLatestReleaseApi = "https://api.github.com/repos/MytakGames/hn-mod-manager/releases/latest";

struct UpdateInfo {
    std::string version;  // "2.1.0"
    std::string pageUrl;  // release page (notes)
    std::string exeUrl;
    std::string shaUrl;
};

struct UpdateCheck {
    bool ok = false;                    // GitHub answered
    std::optional<UpdateInfo> update;   // set when the release is newer than the running version
};

// <0, 0, >0 like strcmp; a leading "v" and missing parts ("2.1" == "2.1.0") are allowed.
int compareVersions(const std::string& a, const std::string& b);
// Reads a GitHub "latest release" answer; nullopt when it is not usable (draft, no exe or checksum asset).
std::optional<UpdateInfo> parseRelease(const std::string& json);
UpdateCheck checkForUpdate(const std::string& currentVersion);

std::string sha256Hex(const std::string& data);  // lowercase hex
// First 64 hex characters of a .sha256 file ("HASH  name"), lowercase; "" when there are none.
std::string parseShaFile(const std::string& text);

fs::path currentExePath();
// Puts newExe in place of target: writes target.new, renames target to target.old (allowed while it runs),
// then target.new to target. Restores the old file on failure. Errors: "update_write".
OpResult replaceExecutable(const fs::path& target, const std::string& newExe);
// Downloads the exe and its checksum, verifies both, then replaceExecutable(currentExePath()).
// Errors: "update_download", "update_verify", "update_write".
OpResult installUpdate(const UpdateInfo& u);
// Removes the <exe>.old an earlier update left behind.
void cleanupAfterUpdate();
// Starts the (new) exe with --updated; the new process waits for this one to close.
bool restartApp();

}  // namespace hn
