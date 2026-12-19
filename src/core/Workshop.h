#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace hn {

namespace fs = std::filesystem;

// Public data of a Steam Workshop item (ISteamRemoteStorage/GetPublishedFileDetails, no API key needed).
struct WorkshopItem {
    std::string id;
    bool found = false;          // false: deleted, private or never existed
    std::string title;
    std::string description;     // BBCode turned into plain text
    std::string previewUrl;
    std::string previewKey;      // changes when the author uploads a new preview image
    fs::path previewFile;        // downloaded copy, empty if none
    std::string creatorId;
    std::string creatorName;     // Steam profile name of the author
    long long timeCreated = 0, timeUpdated = 0;  // unix seconds
    long long fileSize = 0, subscriptions = 0, favorited = 0, views = 0;
    std::vector<std::string> tags;
    long long fetchedAt = 0;     // unix seconds of the last successful download
};
using WorkshopMap = std::map<std::string, WorkshopItem>;

// Cache in <dir>\workshop.json, preview images in <dir>\previews.
fs::path workshopCacheDir();  // %AppData%\HNModManager\cache
WorkshopMap loadWorkshopCache(const fs::path& dir);
bool saveWorkshopCache(const fs::path& dir, const WorkshopMap& items);

struct WorkshopFetch {
    bool ok = false;     // false: Steam could not be reached (the old data is kept)
    WorkshopMap items;   // the requested ids, merged over `known`
};
// Downloads details, author names and preview images. Slow (network): call it off the UI thread.
WorkshopFetch fetchWorkshop(const std::vector<std::string>& ids, const WorkshopMap& known, const fs::path& dir);

// Short stable fingerprint of a text (FNV-1a, hex): the translations bundled with the manager are
// shown only while the Workshop description is still the one they were made from.
std::string textFingerprint(const std::string& text);

std::string bbcodeToText(const std::string& bbcode);
long long unixNow();

}  // namespace hn
