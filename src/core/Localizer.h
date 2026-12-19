#pragma once

#include <map>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace hn::i18n {

using Args = std::vector<std::pair<std::string, std::string>>;

// String tables from locales/*.json (compiled into the exe). Lookups fall back
// to English, then to the key. Switching language applies on the next frame.
class Localizer {
public:
    static constexpr const char* kFallback = "en";

    void loadEmbedded();
    void setLanguage(const std::string& code);
    const std::string& language() const { return current_; }
    bool has(const std::string& code) const { return tables_.count(code) != 0; }

    // Languages in display order: Italian and English first, then by name.
    std::vector<std::string> languages() const;
    std::string displayName(const std::string& code) const;

    const std::string& tr(std::string_view key) const;
    // The text in the current language only (no English fallback), null when missing.
    const std::string* find(std::string_view key) const { return lookup(current_, key); }
    const char* c(std::string_view key) const { return tr(key).c_str(); }
    std::string f(std::string_view key, const Args& args) const;
    // "<key>.one" when n == 1, else "<key>.other"; {count} is filled in.
    std::string plural(std::string_view key, long long n, Args args = {}) const;

    static std::string detectSystemLanguage();

private:
    const std::string* lookup(const std::string& code, std::string_view key) const;
    std::map<std::string, std::unordered_map<std::string, std::string>> tables_;
    std::string current_ = kFallback;
    mutable std::set<std::string, std::less<>> missing_;
};

}  // namespace hn::i18n
