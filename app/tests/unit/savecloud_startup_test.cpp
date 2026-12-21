// PS5 SaveCloud - Manager startup replaces the external ELF-loader dependency.
// Copyright (C) 2026 PS5 SaveCloud contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "garlic/worker.hpp"
#include "garlic/client.hpp"
#include <gtest/gtest.h>
#include <chrono>
#include <thread>
TEST(SaveCloudStartup, ManagerLaunchDoesNotSendADuplicatePayload)
{
    bool launched = false;
    int reads = 0, sends = 0, launches = 0;
    garlic::Worker::Hooks hooks;
    hooks.healthy = [&](garlic::Status *) { return launched; };
    hooks.manager_start = [&](std::string *)
    {
        ++launches;
        launched = true;
        return true;
    };
    hooks.read = [&](const std::string &, std::string *)
    {
        ++reads;
        return false;
    };
    hooks.deliver = [&](const std::vector<std::uint8_t> &, std::string *)
    {
        ++sends;
        return false;
    };
    garlic::Worker worker(hooks);
    ASSERT_TRUE(worker.start({garlic::JobType::startup}));
    garlic::Result result;
    bool received = false;
    for (int i = 0; i < 2000 && !received; i++)
    {
        received = worker.try_result(&result);
        if (!received)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    worker.stop();
    ASSERT_TRUE(received);
    EXPECT_EQ(launches, 1);
    EXPECT_EQ(reads, 0);
    EXPECT_EQ(sends, 0);
    EXPECT_EQ(result.error, "Network access is unavailable in host previews");
}
TEST(SaveCloudStartup, RestrictsManagerRequestsToItsPayloadStartup)
{
    const auto r = garlic::post_manager("/api/titles/close", "{}");
    EXPECT_FALSE(r.ok);
    EXPECT_EQ(r.error, "Unsupported SaveCloud startup request");
}

TEST(SaveCloudStartup, AutoloaderOwnsServiceEvenIfHealthCheckTimesOut)
{
    for (bool available : {false, true})
    {
        int probes = 0;
        garlic::Worker::Hooks hooks;
        hooks.healthy = [&](garlic::Status *) { ++probes; return available; };
        garlic::Worker worker(hooks);
        ASSERT_TRUE(worker.start({garlic::JobType::startup}));
        garlic::Result result;
        bool received = false;
        for (int i = 0; i < 2000 && !received; ++i)
        {
            received = worker.try_result(&result);
            if (!received)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        worker.stop();
        ASSERT_TRUE(received);
        EXPECT_EQ(probes, 1);
        EXPECT_FALSE(result.started_daemon);
        EXPECT_EQ(result.error.empty(), available);
        if (!available)
            EXPECT_NE(result.error.find("autoloader"), std::string::npos);
    }
}
