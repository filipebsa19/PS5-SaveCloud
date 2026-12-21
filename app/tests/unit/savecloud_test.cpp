// PS5 SaveCloud - latest-backup selection and request safety tests.
// Copyright (C) 2026 PS5 SaveCloud contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "garlic/savecloud.hpp"
#include "concept_fixture.hpp"
#include "concepts/concepts.hpp"
#include <gtest/gtest.h>

TEST(SaveCloud, SelectsNewestPerGameAndPrefersExternalForIdenticalCopies)
{
    using garlic::savecloud::Backup;
    auto result = garlic::savecloud::latest(
        std::vector<Backup>{{"PPSA99310", "20240106_old", {}, {}, "console"},
                            {"PPSA99310", "20240107_new", {}, {}, "console"},
                            {"PPSA99310", "20240107_new", {}, {}, "external"},
                            {"PPSA99199", "20240105_zelda", {}, {}, "external"}});
    ASSERT_EQ(result.size(), 2u);
    EXPECT_EQ(result[1].name, "20240107_new");
    EXPECT_EQ(result[1].location, "external");
}
TEST(SaveCloud, RejectsUnrelatedCloudFilesAndRestoreSnapshots)
{
    auto doc = garlic::json::parse(R"({"files":[
      {"id":"bad","name":"20240107-010101_PPSA99310_all_enc.zip","appProperties":{"title_id":"PPSA99310","format":"other"}},
      {"id":"old","name":"20240107-010101_PPSA99310_before_restore.zip","appProperties":{"title_id":"PPSA99310","format":"ps5-savecloud-v2"}},
      {"id":"good","name":"20240107-010101_PPSA99310_all_enc.zip","appProperties":{"title_id":"PPSA99310","format":"ps5-savecloud-v2"}}]})");
    auto result = garlic::savecloud::parse_backups(doc.root, true);
    ASSERT_EQ(result.size(), 1u);
    EXPECT_EQ(result[0].drive_id, "good");
}
TEST(SaveCloud, QuotesPathsWithoutJsonInjection)
{
    const auto value = garlic::savecloud::quote("a\"\\\n\t");
    const auto doc = garlic::json::parse("{\"path\":" + value + "}");
    ASSERT_TRUE(doc.error.empty());
    std::string decoded;
    ASSERT_TRUE(garlic::json::string(doc.root, "path", &decoded));
    EXPECT_EQ(decoded, "a\"\\\n\t");
}
TEST(SaveCloud, KeepsConfirmedProgressAheadOfNewEmptySavesAcrossVerifiedEditions)
{
    using garlic::savecloud::Backup;
    auto result = garlic::savecloud::latest(std::vector<Backup>{
        {"PPSA38500", "20240116-204528_PPSA38500_confirmed.zip", {}, {}, "external"},
        {"PPSA01547", "20240120-120000_PPSA01547_all_enc.zip", {}, {}, "console"},
    });
    ASSERT_EQ(result.size(), 1u);
    EXPECT_EQ(result.front().title, "PPSA38500");
    EXPECT_TRUE(garlic::savecloud::protected_point(result.front()));
}
TEST(SaveCloud, DiscoversConfirmedRecoveryPointsOnDrive)
{
    auto doc = garlic::json::parse(R"({"files":[
      {"id":"confirmed","name":"20240116-204528_PPSA38500_confirmed.zip","appProperties":{"title_id":"PPSA38500","format":"ps5-savecloud-v2"}}
    ]})");
    auto result = garlic::savecloud::parse_backups(doc.root, true);
    ASSERT_EQ(result.size(), 1u);
    EXPECT_TRUE(garlic::savecloud::protected_point(result.front()));
}
TEST(SaveCloud, GroupsFutureGameEditionsByRecordedIdentityAndKeepsTheirHistory)
{
    using garlic::savecloud::Backup;
    std::vector<Backup> backups = {
        {"PPSA70001",
         "20240116-204528_PPSA70001_confirmed.zip",
         {},
         {},
         "external",
         "PS5:future-game",
         "A Future Game",
         "01.000.000"},
        {"PPSA70002",
         "20240120-204528_PPSA70002_all_enc.zip",
         {},
         {},
         "console",
         "PS5:future-game",
         "A Future Game",
         "02.000.000"},
        {"PPSA80001",
         "20240120-204528_PPSA80001_all_enc.zip",
         {},
         {},
         "console",
         "PS5:another-game",
         "Another Future Game",
         "01.000.000"},
    };
    auto games = garlic::savecloud::latest(backups);
    ASSERT_EQ(games.size(), 2u);
    const auto &game = games.back();
    EXPECT_EQ(game.game_name, "A Future Game");
    EXPECT_TRUE(garlic::savecloud::protected_point(game));
    auto history = garlic::savecloud::versions(backups, game);
    ASSERT_EQ(history.size(), 2u);
    EXPECT_EQ(history.front().title, "PPSA70001");
    EXPECT_EQ(history.back().title, "PPSA70002");
}
TEST(SaveCloud, ReadsEditionMetadataFromDriveWithoutAnyGameSpecificRule)
{
    auto doc = garlic::json::parse(
        R"({"files":[{"id":"future","name":"20240120-010101_PPSA70002_all_enc.zip","appProperties":{"title_id":"PPSA70002","format":"ps5-savecloud-v2","game_key":"PS5:future","game_name":"A Future Game","game_version":"02.001.000"}}]})");
    auto result = garlic::savecloud::parse_backups(doc.root, true);
    ASSERT_EQ(result.size(), 1u);
    EXPECT_EQ(result.front().game_key, "PS5:future");
    EXPECT_EQ(result.front().version, "02.001.000");
}
class SaveCloudUi : public hui::testing::ConceptFixture
{
};
TEST_F(SaveCloudUi, RecoveryAndDriveScreensReturnSafelyWithoutWrites)
{
    auto design = hui::concepts::make_savecloud(context_);
    design->enter();
    send(*design, idle(), 0.5f);
    expect_drawable(*design);
    send(*design, press(hui::Action::confirm), 0.2f);
    expect_drawable(*design);
    send(*design, press(hui::Action::back), 0.2f);
    send(*design, nav(hui::Direction::down), 0.2f);
    send(*design, nav(hui::Direction::down), 0.2f);
    send(*design, press(hui::Action::confirm), 0.2f);
    expect_drawable(*design);
    send(*design, press(hui::Action::back), 0.2f);
    expect_drawable(*design);
}
