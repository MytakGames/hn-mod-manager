#pragma once

#include <optional>
#include <string>

namespace hn::net {

// Plain HTTPS through WinHTTP (system proxy settings, 15 s timeouts). nullopt on any error or non-200 status.
std::optional<std::string> get(const std::string& url, size_t maxBytes = 16u << 20);
std::optional<std::string> postForm(const std::string& url, const std::string& body);

}  // namespace hn::net
