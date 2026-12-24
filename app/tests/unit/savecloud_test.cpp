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

TEST(SaveCloud, MatchDriveByArchiveAndNotBySimilarGame)
{
    using namespace garlic::savecloud;
    Backup disk{"PPSA99310","20261103-100500_PPSA99310_abc_all_enc.zip","/usb/file","","external"};
    disk.bytes=128;
    Backup drive=disk;
    drive.location="Google Drive";drive.drive_id="a";drive.path.clear();
    EXPECT_TRUE(same_archive(disk,drive));
    drive.bytes=129;EXPECT_FALSE(same_archive(disk,drive));
    drive.bytes=128;drive.title="PPSA99999";EXPECT_FALSE(same_archive(disk,drive));
    drive.title=disk.title;drive.name[14]='1';EXPECT_FALSE(same_archive(disk,drive));
    drive.name=disk.name;disk.bytes=drive.bytes=0;EXPECT_FALSE(same_archive(disk,drive));
}

TEST(SaveCloud, CleanOnlyOlderCopiesAndRespectTargetAndEdition)
{
    using namespace garlic::savecloud;
    Backup keep{"PPSA99310","20261103-100500_PPSA99310_all_enc.zip","/keep","","external"};
    Backup a=keep;
    EXPECT_FALSE(older_copy(a,keep,0));
    a.name="20261103-100501_PPSA99310_all_enc.zip";
    EXPECT_FALSE(older_copy(a,keep,0));
    a.name="20261103-100459_PPSA99310_all_enc.zip";
    EXPECT_TRUE(older_copy(a,keep,0));EXPECT_TRUE(older_copy(a,keep,2));
    EXPECT_FALSE(older_copy(a,keep,1));EXPECT_FALSE(older_copy(a,keep,3));
    auto c=a;c.location="Google Drive";c.path.clear();c.drive_id="cloud1";
    EXPECT_TRUE(older_copy(c,keep,1));EXPECT_FALSE(older_copy(c,keep,2));
    EXPECT_FALSE(same_copy(a,c));
    auto p=a;p.name="20261103-100459_PPSA99310_confirmed.zip";
    EXPECT_FALSE(older_copy(p,keep,0));
    auto other=a;other.title="PPSA99199";EXPECT_FALSE(older_copy(other,keep,0));
    std::vector<Backup> library{a,c,p,other,keep};
    std::erase_if(library,[&](const Backup &x){return older_copy(x,keep,1);});
    ASSERT_EQ(library.size(),4u);
    EXPECT_TRUE(same_copy(a,library.front()));
    EXPECT_TRUE(same_copy(keep,library.back()));
}
TEST_F(SaveCloudUi, MarkReviewAndBackInHistory)
{
    auto design=hui::concepts::make_savecloud(context_);design->enter();
    send(*design,idle(),0.5f);
    for(int i=0;i<2;i++)send(*design,press(hui::Action::confirm),0.2f);
    for(int i=0;i<2;i++){
        send(*design,nav(hui::Direction::down),0.2f);
        send(*design,press(hui::Action::west),0.2f);
    }
    send(*design,press(hui::Action::north),0.2f);expect_drawable(*design);
    send(*design,press(hui::Action::back),0.2f);expect_drawable(*design);
}

TEST(SaveCloud, CardDeletionIsRestrictedToExactEdition)
{
    using namespace garlic::savecloud;
    Backup old{"PPSA38500","20261216-121212_PPSA38500_all_enc.zip","/a",{},"console","shared","GTA",{},90};
    auto disk=old;disk.path="/b";disk.location="external";
    auto cloud=old;cloud.path.clear();cloud.drive_id="id";cloud.location="Google Drive";
    auto current=old;current.title="PPSA01547";current.path="/current";
    auto choices=edition_copies({old,disk,cloud,cloud,current},old.title);
    ASSERT_EQ(choices.size(),3u);
    for(const auto &b:choices){EXPECT_EQ(b.title,old.title);EXPECT_TRUE(same_archive(b,old));}
    EXPECT_FALSE(same_archive(current,old));
    EXPECT_FALSE(same_copy(disk,old));
}
TEST(SaveCloud, LocalSafetyCopiesNeedMatchingTitle)
{
    auto doc=garlic::json::parse(R"({"backups":[
     {"title_id":"PPSA38500","path":"/x/20261216-123456_PPSA38500_before_restore.zip","location":"external"},
     {"title_id":"PPSA38500","path":"/x/20261216-123456_PPSA01547_before_restore.zip","location":"external"}]})");
    EXPECT_EQ(garlic::savecloud::parse_backups(doc.root,false).size(),1u);
}
TEST(SaveCloud, UnifiedLibraryKeepsRestoreOrigins)
{
    using namespace garlic::savecloud;
    std::vector<Backup> a(7);
    for(int i=0;i<7;i++){
        auto &b=a[i];b.title="PPSA0000"+std::to_string(i);b.path="/"+b.title;
        b.name="20261216-121212_"+b.title+"_all_enc.zip";
        b.game_name=i<4?"Phantom Blade Zero":"";
    }
    a[1].game_name="PHANTOM BLADE™ ZERO";a[2].game_name="";
    Backup s=a[2];s.game_name="Phantom Blade Zero®";
    a[3].game_name+=" 2";a[4].game_name=a[0].game_name;a[4].game_key="PS4:other";
    resolve_library(a,{s});
    EXPECT_EQ(game_copies(a,a[0]).size(),3u);
    EXPECT_FALSE(same_archive(a[0],a[1]));
    EXPECT_FALSE(same_game(a[5],a[6]));
    EXPECT_EQ(a[2].title,"PPSA00002");
}
TEST(SaveCloud, ManualMultiSelectOnlyChangesChosenCopies)
{
    using namespace garlic::savecloud;
    Backup a,b,c;
    a.path="/first";b.path="/second";c.drive_id="drive";
    std::vector<Backup> picked;
    toggle_copies(picked,{b});
    toggle_copies(picked,{a,c});
    ASSERT_EQ(picked.size(),3u);
    toggle_copies(picked,{a,c});
    ASSERT_EQ(picked.size(),1u);
    EXPECT_TRUE(same_copy(b,picked.front()));
    toggle_copies(picked,{b});
    EXPECT_TRUE(picked.empty());
    picked.push_back(a);
    toggle_copies(picked,{a,c});
    EXPECT_EQ(picked.size(),2u);
}
