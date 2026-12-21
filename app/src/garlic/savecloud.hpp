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
};
std::string quote(std::string_view value);
std::vector<Backup> parse_backups(const json::Value &root, bool drive);
std::vector<Backup> latest(std::vector<Backup> backups);
bool protected_point(const Backup &backup);
std::vector<Backup> versions(std::vector<Backup> backups, const Backup &game);
std::string display_title(std::string_view title);
} // namespace garlic::savecloud
