#include "core/Net.h"

#include <windows.h>
#include <winhttp.h>

#include "core/Util.h"

namespace hn::net {
namespace {

struct Handle {
    HINTERNET h = nullptr;
    explicit Handle(HINTERNET x) : h(x) {}
    ~Handle() {
        if (h) WinHttpCloseHandle(h);
    }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    explicit operator bool() const { return h != nullptr; }
};

std::optional<std::string> request(const wchar_t* verb, const std::string& url, const std::string* body, size_t maxBytes) {
    const std::wstring wurl = toWide(url);
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256] = {}, path[2048] = {};
    uc.lpszHostName = host;
    uc.dwHostNameLength = 255;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 2047;
    wchar_t extra[2048] = {};
    uc.lpszExtraInfo = extra;
    uc.dwExtraInfoLength = 2047;
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) return std::nullopt;
    const std::wstring object = std::wstring(path) + extra;

    Handle session(WinHttpOpen(L"HNModManager/2", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                               WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session) return std::nullopt;
    WinHttpSetTimeouts(session.h, 15000, 15000, 15000, 15000);
    Handle conn(WinHttpConnect(session.h, host, uc.nPort, 0));
    if (!conn) return std::nullopt;
    const DWORD flags = uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
    Handle req(WinHttpOpenRequest(conn.h, verb, object.c_str(), nullptr, WINHTTP_NO_REFERER,
                                  WINHTTP_DEFAULT_ACCEPT_TYPES, flags));
    if (!req) return std::nullopt;
    DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    WinHttpSetOption(req.h, WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof(redirect));

    BOOL sent;
    if (body) {
        const wchar_t* headers = L"Content-Type: application/x-www-form-urlencoded\r\n";
        sent = WinHttpSendRequest(req.h, headers, static_cast<DWORD>(-1L), const_cast<char*>(body->data()),
                                  static_cast<DWORD>(body->size()), static_cast<DWORD>(body->size()), 0);
    } else {
        sent = WinHttpSendRequest(req.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    }
    if (!sent || !WinHttpReceiveResponse(req.h, nullptr)) return std::nullopt;

    DWORD status = 0, size = sizeof(status);
    WinHttpQueryHeaders(req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                        &status, &size, WINHTTP_NO_HEADER_INDEX);
    if (status != 200) return std::nullopt;

    std::string out;
    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(req.h, &avail)) return std::nullopt;
        if (avail == 0) break;
        if (out.size() + avail > maxBytes) return std::nullopt;
        const size_t old = out.size();
        out.resize(old + avail);
        DWORD read = 0;
        if (!WinHttpReadData(req.h, out.data() + old, avail, &read)) return std::nullopt;
        out.resize(old + read);
    }
    return out;
}

}  // namespace

std::optional<std::string> get(const std::string& url, size_t maxBytes) { return request(L"GET", url, nullptr, maxBytes); }

std::optional<std::string> postForm(const std::string& url, const std::string& body) {
    return request(L"POST", url, &body, 16u << 20);
}

}  // namespace hn::net
