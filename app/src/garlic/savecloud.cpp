// PS5 SaveCloud - recovery catalogue and safe JSON request construction.
// Copyright (C) 2026 PS5 SaveCloud contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "garlic/savecloud.hpp"
#include <algorithm>
#include <cstdio>
#include <unordered_map>
namespace garlic::savecloud
{
bool protected_point(const Backup &backup)
{
    return backup.name.ends_with("_confirmed.zip");
}
static std::string_view family(const Backup &backup)
{
    if (!backup.game_key.empty())
        return backup.game_key;
    if (backup.title == "PPSA38500" || backup.title == "PPSA01547")
        return "PPSA01547";
    return backup.title;
}
static std::vector<Backup> identities(std::vector<Backup> backups)
{
    std::unordered_map<std::string, std::pair<std::string, std::string>> known;
    for (const auto &b : backups)
        if (!b.game_key.empty())
        {
            known[b.title] = {b.game_key, b.game_name};
            // Old personal backups predate identity metadata for this tested pair.
            if (b.title == "PPSA38500" || b.title == "PPSA01547")
                known[b.title == "PPSA38500" ? "PPSA01547" : "PPSA38500"] = {b.game_key,
                                                                             b.game_name};
        }
    for (auto &b : backups)
        if (b.game_key.empty())
            if (auto found = known.find(b.title); found != known.end())
            {
                b.game_key = found->second.first;
                b.game_name = found->second.second;
            }
    return backups;
}
std::string quote(std::string_view value)
{
    std::string out = "\"";
    for (const unsigned char c : value)
    {
        if (c == '"' || c == '\\')
        {
            out += '\\';
            out += static_cast<char>(c);
        }
        else if (c < 32)
        {
            char escaped[7];
            std::snprintf(escaped, sizeof escaped, "\\u%04x", c);
            out += escaped;
        }
        else
            out += static_cast<char>(c);
    }
    return out + '"';
}
std::vector<Backup> parse_backups(const json::Value &root, bool drive)
{
    std::vector<Backup> out;
    const auto *array = json::array(root, drive ? "files" : "backups");
    if (!array)
        return out;
    for (const auto &item : array->elements)
    {
        Backup b;
        if (drive)
        {
            const auto *properties = item.member("appProperties");
            std::string format;
            if (!properties || !json::string(*properties, "format", &format) ||
                format != "ps5-savecloud-v2")
                continue;
            json::string(*properties, "title_id", &b.title);
            json::string(item, "name", &b.name);
            json::string(item, "id", &b.drive_id);
            b.location = "Google Drive";
            if (b.drive_id.empty())
                continue;
        }
        else
        {
            json::string(item, "title_id", &b.title);
            json::string(item, "path", &b.path);
            json::string(item, "location", &b.location);
            b.name = b.path.substr(b.path.find_last_of('/') + 1);
            if (b.path.empty())
                continue;
        }
        if (b.title.size() != 9 || b.title.substr(0, 4) != "PPSA" ||
            !std::all_of(b.title.begin() + 4, b.title.end(),
                         [](char c) { return c >= '0' && c <= '9'; }))
            continue;
        if (b.name.size() < 16 || (!b.name.ends_with("_all_enc.zip") && !protected_point(b)))
            continue;
        const auto *identity = drive ? item.member("appProperties") : &item;
        if (identity)
        {
            json::string(*identity, "game_key", &b.game_key);
            json::string(*identity, "game_name", &b.game_name);
            json::string(*identity, "game_version", &b.version);
        }
        out.push_back(std::move(b));
    }
    return out;
}
std::vector<Backup> latest(std::vector<Backup> backups)
{
    backups = identities(std::move(backups));
    std::stable_sort(backups.begin(), backups.end(),
                     [](const Backup &a, const Backup &b)
                     {
                         if (family(a) != family(b))
                             return family(a) < family(b);
                         if (protected_point(a) != protected_point(b))
                             return protected_point(a);
                         if (a.name != b.name)
                             return a.name > b.name;
                         return a.location == "external" && b.location != "external";
                     });
    backups.erase(std::unique(backups.begin(), backups.end(), [](const Backup &a, const Backup &b)
                              { return family(a) == family(b); }),
                  backups.end());
    return backups;
}
std::vector<Backup> versions(std::vector<Backup> backups, const Backup &game)
{
    backups = identities(std::move(backups));
    Backup selected = game;
    if (selected.game_key.empty())
        for (const auto &b : backups)
            if (b.title == selected.title && !b.game_key.empty())
            {
                selected.game_key = b.game_key;
                break;
            }
    backups.erase(std::remove_if(backups.begin(), backups.end(),
                                 [&](const Backup &b) { return family(b) != family(selected); }),
                  backups.end());
    std::stable_sort(backups.begin(), backups.end(),
                     [](const Backup &a, const Backup &b)
                     {
                         if (protected_point(a) != protected_point(b))
                             return protected_point(a);
                         if (a.name != b.name)
                             return a.name > b.name;
                         return a.location == "external" && b.location != "external";
                     });
    return backups;
}
std::string display_title(std::string_view title)
{
    if (title == "PPSA38500" || title == "PPSA01547")
        return "Grand Theft Auto VI";
    if (title == "PPSA99199")
        return "The Legend of Zelda: Tears of the Kingdom";
    if (title == "PPSA99310")
        return "Super Mario Bros. Wonder";
    if (title == "PPSA93339")
        return "The Legend of Zelda: Ocarina of Time";
    if (title == "PPSA99200")
        return "Donkey Kong Bananza";
    return std::string(title);
}
} // namespace garlic::savecloud
