#include <algorithm>
// PS5 SaveCloud - recovery catalogue and safe JSON request construction.
// Copyright (C) 2026 PS5 SaveCloud contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "garlic/json.hpp"
#include <string>
#include <vector>
namespace garlic::savecloud
{
struct Backup
{
    std::string title, name, path, drive_id, location;
    std::string game_key = {}, game_name = {}, version = {};
    unsigned long long bytes = 0;
    std::string integrity = {};
};
inline bool same_archive(const Backup &a,const Backup &b)
{
    return a.bytes && a.bytes==b.bytes && !a.title.empty() && a.title==b.title &&
           !a.name.empty() && a.name==b.name;
}
// Raw title identifiers are retained for storage and individual operations.
void resolve_library(std::vector<Backup> &backups,const std::vector<Backup> &sources);
inline bool same_game(const Backup &a,const Backup &b)
{
    return a.title==b.title||(!a.game_key.empty()&&a.game_key==b.game_key);
}
inline std::vector<Backup> game_copies(const std::vector<Backup> &all,const Backup &selected)
{
    std::vector<Backup> result;
    for(const auto &b:all)if(same_game(b,selected)){
        bool duplicate=false;
        for(const auto &x:result)if(b.path==x.path&&b.drive_id==x.drive_id){duplicate=true;break;}
        if(!duplicate)result.push_back(b);
    }
    return result;
}
inline std::vector<Backup> edition_copies(const std::vector<Backup>& all,const std::string& id)
{
    std::vector<Backup> result;
    for(const auto &b:all)if(b.title==id){
        bool duplicate=false;
        for(const auto &x:result)if(b.path==x.path&&b.drive_id==x.drive_id){duplicate=true;break;}
        if(!duplicate)result.push_back(b);
    }
    return result;
}
std::string quote(std::string_view value);
std::vector<Backup> parse_backups(const json::Value &root, bool drive);
std::vector<Backup> latest(std::vector<Backup> backups);
bool protected_point(const Backup &backup);
inline bool same_copy(const Backup &a,const Backup &b)
{
    return a.title==b.title && a.name==b.name && a.path==b.path && a.drive_id==b.drive_id;
}
inline void toggle_copies(std::vector<Backup> &picked,const std::vector<Backup> &copies)
{
    auto has=[&](const auto &b){return std::any_of(picked.begin(),picked.end(),[&](const auto &x){return same_copy(x,b);});};
    if(std::all_of(copies.begin(),copies.end(),has))
        std::erase_if(picked,[&](const auto &x){return std::any_of(copies.begin(),copies.end(),[&](const auto &b){return same_copy(x,b);});});
    else for(const auto &b:copies)if(!has(b))picked.push_back(b);
}
inline bool older_copy(const Backup &b,const Backup &keep,int scope)
{
    if(!same_game(b,keep) || protected_point(b) || b.name.size()<16 || keep.name.size()<16 ||
       b.name.compare(0,15,keep.name,0,15)>=0 || !b.name.ends_with("_all_enc.zip"))return false;
    return scope==0 || (scope==1 && !b.drive_id.empty()) ||
           (scope==2 && b.location=="external") || (scope==3 && b.location=="console");
}
std::vector<Backup> versions(std::vector<Backup> backups, const Backup &game);
std::string display_title(std::string_view title);
} // namespace garlic::savecloud
