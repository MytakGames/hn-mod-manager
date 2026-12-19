#include "core/Updater.h"

#include <windows.h>
#include <bcrypt.h>

#include <cctype>
#include <sstream>
#include <vector>

#include "core/Net.h"
#include "nlohmann/json.hpp"

namespace hn {
namespace {

std::vector<long> versionParts(std::string v) {
    v = trim(v);
    if (!v.empty() && (v[0] == 'v' || v[0] == 'V')) v.erase(0, 1);
    std::vector<long> parts;
    std::stringstream ss(v);
    std::string item;
    while (std::getline(ss, item, '.')) {
        long n = 0;
        size_t i = 0;
        while (i < item.size() && std::isdigit(static_cast<unsigned char>(item[i]))) n = n * 10 + (item[i++] - '0');
        parts.push_back(n);
        if (i < item.size()) break;  // "2.1.0-beta": stop at the suffix
    }
    while (parts.size() < 3) parts.push_back(0);
    return parts;
}

}  // namespace

int compareVersions(const std::string& a, const std::string& b) {
    const auto pa = versionParts(a), pb = versionParts(b);
    for (size_t i = 0; i < std::max(pa.size(), pb.size()); ++i) {
        const long x = i < pa.size() ? pa[i] : 0, y = i < pb.size() ? pb[i] : 0;
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

std::optional<UpdateInfo> parseRelease(const std::string& json) {
    const auto j = nlohmann::json::parse(json, nullptr, false);
    if (!j.is_object()) return std::nullopt;
    if (j.value("draft", false) || j.value("prerelease", false)) return std::nullopt;
    UpdateInfo u;
    u.version = j.value("tag_name", std::string());
    if (!u.version.empty() && (u.version[0] == 'v' || u.version[0] == 'V')) u.version.erase(0, 1);
    u.pageUrl = j.value("html_url", std::string());
    if (u.version.empty()) return std::nullopt;
    if (j.contains("assets") && j["assets"].is_array()) {
        for (const auto& a : j["assets"]) {
            if (!a.is_object()) continue;
            const std::string name = lower(a.value("name", std::string()));
            const std::string url = a.value("browser_download_url", std::string());
            if (url.rfind("https://", 0) != 0) continue;
            if (name == "hnmodmanager.exe") u.exeUrl = url;
            if (name == "hnmodmanager.exe.sha256") u.shaUrl = url;
        }
    }
    if (u.exeUrl.empty() || u.shaUrl.empty()) return std::nullopt;
    if (u.pageUrl.rfind("https://", 0) != 0) u.pageUrl = std::string(kRepoUrl) + "/releases/latest";
    return u;
}

UpdateCheck checkForUpdate(const std::string& currentVersion) {
    UpdateCheck r;
    const auto body = net::get(kLatestReleaseApi, 4u << 20);
    if (!body) return r;
    r.ok = true;
    if (auto u = parseRelease(*body); u && compareVersions(u->version, currentVersion) > 0) r.update = std::move(u);
    return r;
}

std::string sha256Hex(const std::string& data) {
    std::string out;
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return out;
    BCRYPT_HASH_HANDLE h = nullptr;
    unsigned char digest[32] = {};
    if (BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0) == 0) {
        bool ok = true;
        size_t off = 0;
        while (ok && off < data.size()) {  // BCryptHashData takes a ULONG length
            const ULONG n = static_cast<ULONG>(std::min<size_t>(data.size() - off, 1u << 30));
            ok = BCryptHashData(h, reinterpret_cast<PUCHAR>(const_cast<char*>(data.data() + off)), n, 0) == 0;
            off += n;
        }
        if (ok && BCryptFinishHash(h, digest, sizeof(digest), 0) == 0) {
            static const char* hex = "0123456789abcdef";
            for (unsigned char c : digest) {
                out += hex[c >> 4];
                out += hex[c & 15];
            }
        }
        BCryptDestroyHash(h);
    }
    BCryptCloseAlgorithmProvider(alg, 0);
    return out;
}

std::string parseShaFile(const std::string& text) {
    std::string hex;
    for (char c : text) {
        if (std::isxdigit(static_cast<unsigned char>(c)))
            hex += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        else if (!hex.empty())
            break;
        if (hex.size() == 64) break;
    }
    return hex.size() == 64 ? hex : std::string();
}

fs::path currentExePath() {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (n == 0) return {};
        if (n < buf.size()) {
            buf.resize(n);
            return fs::path(buf);
        }
        buf.resize(buf.size() * 2);
    }
}

OpResult replaceExecutable(const fs::path& target, const std::string& newExe) {
    OpResult r;
    r.error = "update_write";
    r.path = target;
    fs::path fresh = target, old = target;
    fresh += L".new";
    old += L".old";
    std::error_code ec;
    fs::remove(fresh, ec);
    if (!writeFileAtomic(fresh, newExe)) {
        r.detail = pathUtf8(target.parent_path());
        return r;
    }
    // an .old from an earlier update may still be there (deleted on the next start)
    if (fs::exists(old, ec) && !DeleteFileW(old.c_str())) {
        // still locked: move it out of the way under another name
        fs::path stale = old;
        stale += L"." + std::to_wstring(GetTickCount64());
        MoveFileExW(old.c_str(), stale.c_str(), MOVEFILE_REPLACE_EXISTING);
        MoveFileExW(stale.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    }
    if (!MoveFileExW(target.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        r.detail = pathUtf8(target.parent_path());
        fs::remove(fresh, ec);
        return r;
    }
    if (!MoveFileExW(fresh.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        MoveFileExW(old.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING);  // put the old one back
        fs::remove(fresh, ec);
        r.detail = pathUtf8(target.parent_path());
        return r;
    }
    r.ok = true;
    r.error.clear();
    return r;
}

OpResult installUpdate(const UpdateInfo& u) {
    OpResult r;
    const auto exe = net::get(u.exeUrl, 64u << 20);
    const auto sha = net::get(u.shaUrl, 4096);
    if (!exe || !sha) {
        r.error = "update_download";
        return r;
    }
    const std::string want = parseShaFile(*sha);
    if (want.empty() || exe->size() < 4096 || exe->compare(0, 2, "MZ") != 0 || sha256Hex(*exe) != want) {
        r.error = "update_verify";
        return r;
    }
    return replaceExecutable(currentExePath(), *exe);
}

void cleanupAfterUpdate() {
    fs::path old = currentExePath();
    if (old.empty()) return;
    old += L".old";
    std::error_code ec;
    if (fs::exists(old, ec)) DeleteFileW(old.c_str());
}

bool restartApp() {
    const fs::path exe = currentExePath();
    if (exe.empty()) return false;
    std::wstring cmd = L"\"" + exe.wstring() + L"\" --updated";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    const std::wstring dir = exe.parent_path().wstring();
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi))
        return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

}  // namespace hn
