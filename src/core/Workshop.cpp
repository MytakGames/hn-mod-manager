#include "core/Workshop.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <nlohmann/json.hpp>
#include <regex>
#include <set>

#include "core/Net.h"
#include "core/Util.h"

namespace hn {
namespace {

using json = nlohmann::json;

constexpr const char* kDetailsUrl = "https://api.steampowered.com/ISteamRemoteStorage/GetPublishedFileDetails/v1/";

long long num(const json& j, const char* k) {
    const auto it = j.find(k);
    if (it == j.end()) return 0;
    if (it->is_number_integer()) return it->get<long long>();
    if (it->is_string()) {
        try {
            return std::stoll(it->get<std::string>());
        } catch (const std::exception&) {
        }
    }
    return 0;
}

std::string str(const json& j, const char* k) {
    const auto it = j.find(k);
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}

bool digitsOnly(const std::string& s) {
    if (s.empty() || s.size() > 20) return false;
    for (char c : s)
        if (c < '0' || c > '9') return false;
    return true;
}

// <steamID><![CDATA[name]]></steamID> from the public profile XML.
std::string fetchPersonaName(const std::string& steamId) {
    if (!digitsOnly(steamId)) return {};
    const auto xml = net::get("https://steamcommunity.com/profiles/" + steamId + "/?xml=1", 1u << 20);
    if (!xml) return {};
    static const std::regex re("<steamID><!\\[CDATA\\[([\\s\\S]*?)\\]\\]></steamID>");
    std::smatch m;
    if (std::regex_search(*xml, m, re)) return trim(m[1].str());
    return {};
}

}  // namespace

std::string textFingerprint(const std::string& text) {
    unsigned long long h = 1469598103934665603ull;  // FNV-1a: the same value on every PC and build
    for (unsigned char c : text) h = (h ^ c) * 1099511628211ull;
    char buf[17];
    std::snprintf(buf, sizeof(buf), "%016llx", h);
    return buf;
}

long long unixNow() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

fs::path workshopCacheDir() { return appDataDir() / L"cache"; }

std::string bbcodeToText(const std::string& in) {
    std::string s = in;
    // drop whole elements that have no readable text
    static const std::regex dropBlocks(R"(\[(img|previewyoutube|previewicon)[^\]]*\][\s\S]*?\[/\1\])", std::regex::icase);
    s = std::regex_replace(s, dropBlocks, "");
    // [url=link]text[/url] -> text, [url]link[/url] -> link
    static const std::regex urlNamed(R"(\[url=[^\]]*\]([\s\S]*?)\[/url\])", std::regex::icase);
    s = std::regex_replace(s, urlNamed, "$1");
    // list items and headings on their own lines
    static const std::regex bullet(R"(\[\*\])");
    s = std::regex_replace(s, bullet, "\n• ");
    static const std::regex headOpen(R"(\[h[1-3]\])", std::regex::icase);
    s = std::regex_replace(s, headOpen, "\n");
    static const std::regex headClose(R"(\[/h[1-3]\])", std::regex::icase);
    s = std::regex_replace(s, headClose, "\n");
    static const std::regex hr(R"(\[hr\]\s*\[/hr\]|\[hr\])", std::regex::icase);
    s = std::regex_replace(s, hr, "\n");
    // every other known tag goes away, its text stays
    static const std::regex tags(
        R"(\[/?(b|i|u|s|strike|url|list|olist|quote|code|spoiler|noparse|table|tr|td|th|h1|h2|h3|img|hr)(=[^\]]*)?\])",
        std::regex::icase);
    s = std::regex_replace(s, tags, "");
    // tidy whitespace
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\r') continue;
        out += s[i];
    }
    static const std::regex spacesBeforeNl("[ \\t]+\\n");
    out = std::regex_replace(out, spacesBeforeNl, "\n");
    static const std::regex bulletGap("\\n\\s*\\n(• )");  // list items one per line
    out = std::regex_replace(out, bulletGap, "\n$1");
    out = std::regex_replace(out, bulletGap, "\n$1");
    static const std::regex manyNl("\\n{3,}");
    out = std::regex_replace(out, manyNl, "\n\n");
    return trim(out);
}

WorkshopMap loadWorkshopCache(const fs::path& dir) {
    WorkshopMap out;
    const auto text = readFile(dir / L"workshop.json");
    if (!text) return out;
    try {
        const json j = json::parse(*text);
        for (const auto& e : j) {
            WorkshopItem w;
            w.id = str(e, "id");
            if (!digitsOnly(w.id)) continue;
            w.found = e.value("found", false);
            w.title = str(e, "title");
            w.description = str(e, "description");
            w.previewUrl = str(e, "previewUrl");
            w.previewKey = str(e, "previewKey");
            const std::string pf = str(e, "previewFile");
            if (!pf.empty() && fs::exists(dir / L"previews" / toWide(pf))) w.previewFile = dir / L"previews" / toWide(pf);
            w.creatorId = str(e, "creatorId");
            w.creatorName = str(e, "creatorName");
            w.timeCreated = num(e, "timeCreated");
            w.timeUpdated = num(e, "timeUpdated");
            w.fileSize = num(e, "fileSize");
            w.subscriptions = num(e, "subscriptions");
            w.favorited = num(e, "favorited");
            w.views = num(e, "views");
            if (e.contains("tags") && e["tags"].is_array())
                for (const auto& t : e["tags"])
                    if (t.is_string()) w.tags.push_back(t.get<std::string>());
            w.fetchedAt = num(e, "fetchedAt");
            out[w.id] = std::move(w);
        }
    } catch (const std::exception&) {
        // corrupted cache: start again from Steam
    }
    return out;
}

bool saveWorkshopCache(const fs::path& dir, const WorkshopMap& items) {
    json j = json::array();
    for (const auto& [id, w] : items) {
        j.push_back({{"id", w.id},
                     {"found", w.found},
                     {"title", w.title},
                     {"description", w.description},
                     {"previewUrl", w.previewUrl},
                     {"previewKey", w.previewKey},
                     {"previewFile", w.previewFile.empty() ? "" : pathUtf8(w.previewFile.filename())},
                     {"creatorId", w.creatorId},
                     {"creatorName", w.creatorName},
                     {"timeCreated", w.timeCreated},
                     {"timeUpdated", w.timeUpdated},
                     {"fileSize", w.fileSize},
                     {"subscriptions", w.subscriptions},
                     {"favorited", w.favorited},
                     {"views", w.views},
                     {"tags", w.tags},
                     {"fetchedAt", w.fetchedAt}});
    }
    return writeFileAtomic(dir / L"workshop.json", j.dump(1));
}

WorkshopFetch fetchWorkshop(const std::vector<std::string>& ids, const WorkshopMap& known, const fs::path& dir) {
    WorkshopFetch result;
    result.items = known;
    std::vector<std::string> valid;
    for (const auto& id : ids)
        if (digitsOnly(id) && std::find(valid.begin(), valid.end(), id) == valid.end()) valid.push_back(id);
    if (valid.empty()) {
        result.ok = true;
        return result;
    }

    std::string body = "itemcount=" + std::to_string(valid.size());
    for (size_t i = 0; i < valid.size(); ++i) body += "&publishedfileids[" + std::to_string(i) + "]=" + valid[i];
    const auto response = net::postForm(kDetailsUrl, body);
    if (!response) return result;
    json j;
    try {
        j = json::parse(*response);
    } catch (const std::exception&) {
        return result;
    }
    const auto details = j.contains("response") ? j["response"].value("publishedfiledetails", json::array()) : json::array();
    if (!details.is_array()) return result;
    result.ok = true;

    const fs::path previews = dir / L"previews";
    std::error_code ec;
    fs::create_directories(previews, ec);
    const long long now = unixNow();
    std::map<std::string, std::string> names;  // creator id -> name, from the cache first
    for (const auto& [id, w] : known)
        if (!w.creatorId.empty() && !w.creatorName.empty()) names[w.creatorId] = w.creatorName;

    for (const auto& d : details) {
        const std::string id = str(d, "publishedfileid");
        if (!digitsOnly(id)) continue;
        WorkshopItem w = known.count(id) ? known.at(id) : WorkshopItem{};
        w.id = id;
        w.fetchedAt = now;
        w.found = num(d, "result") == 1 && num(d, "consumer_app_id") == 521890;
        if (!w.found) {
            result.items[id] = std::move(w);
            continue;
        }
        w.title = trim(str(d, "title"));
        w.description = bbcodeToText(str(d, "description"));
        w.previewUrl = str(d, "preview_url");
        w.creatorId = str(d, "creator");
        w.timeCreated = num(d, "time_created");
        w.timeUpdated = num(d, "time_updated");
        w.fileSize = num(d, "file_size");
        w.subscriptions = num(d, "subscriptions");
        w.favorited = num(d, "favorited");
        w.views = num(d, "views");
        w.tags.clear();
        if (d.contains("tags") && d["tags"].is_array())
            for (const auto& t : d["tags"])
                if (t.is_object() && t.contains("tag") && t["tag"].is_string()) w.tags.push_back(t["tag"].get<std::string>());

        // preview image: downloaded again only when the author changed it
        std::string key = str(d, "hcontent_preview");
        if (!digitsOnly(key)) key = std::to_string(std::hash<std::string>{}(w.previewUrl));
        const fs::path file = previews / toWide(id + "_" + key + ".img");
        if (fs::exists(file, ec) && fs::file_size(file, ec) > 0) {
            w.previewFile = file;
        } else if (w.previewUrl.rfind("https://", 0) == 0) {
            if (const auto img = net::get(w.previewUrl, 8u << 20); img && !img->empty() && writeFileAtomic(file, *img)) {
                // the old image of this item is not needed any more
                for (const auto& f : fs::directory_iterator(previews, ec)) {
                    const std::string n = pathUtf8(f.path().filename());
                    if (n.rfind(id + "_", 0) == 0 && f.path() != file) fs::remove(f.path(), ec);
                }
                w.previewFile = file;
            }
        }
        w.previewKey = key;

        if (!w.creatorId.empty()) {
            auto it = names.find(w.creatorId);
            if (it == names.end()) it = names.emplace(w.creatorId, fetchPersonaName(w.creatorId)).first;
            if (!it->second.empty()) w.creatorName = it->second;
        }
        result.items[id] = std::move(w);
    }

    saveWorkshopCache(dir, result.items);
    return result;
}

}  // namespace hn
