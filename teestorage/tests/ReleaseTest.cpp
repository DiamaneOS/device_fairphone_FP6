// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

#include "../Release.h"

#include <errno.h>
#include <gtest/gtest.h>

#include <map>

namespace teestorage {
namespace {

struct FakeMounts {
    // What each call for a path answers, the last answer stays.
    std::map<std::string, std::vector<int>> answers;
    int freezeAnswer = 0;
    std::vector<std::string> calls;
    int pauses = 0;

    bool run(int maxTries = 5) {
        return release(
                {"a", "b"},
                {.freeze =
                         [this] {
                             calls.push_back("freeze");
                             return freezeAnswer;
                         },
                 .unmount =
                         [this](const std::string& path) {
                             calls.push_back(path);
                             auto& left = answers.at(path);
                             const int answer = left.front();
                             if (left.size() > 1) left.erase(left.begin());
                             return answer;
                         },
                 .pause = [this] { pauses++; }},
                maxTries);
    }
};

using Calls = std::vector<std::string>;

TEST(ReleaseTest, MountsStayWithoutAFreeze) {
    for (const int error : {EBUSY, EPERM, EACCES, ENOENT, EINVAL, EOPNOTSUPP}) {
        FakeMounts mounts{.answers = {{"a", {0}}, {"b", {0}}}, .freezeAnswer = error};
        EXPECT_FALSE(mounts.run());
        EXPECT_EQ(mounts.calls, Calls({"freeze"}));
    }
}

TEST(ReleaseTest, RemovesBothAtOnce) {
    FakeMounts mounts{.answers = {{"a", {0}}, {"b", {0}}}};
    EXPECT_TRUE(mounts.run());
    EXPECT_EQ(mounts.calls, Calls({"freeze", "a", "b"}));
    EXPECT_EQ(mounts.pauses, 0);
}

TEST(ReleaseTest, TriesOnlyTheBusyOneAgain) {
    FakeMounts mounts{.answers = {{"a", {EBUSY, EBUSY, 0}}, {"b", {0}}}};
    EXPECT_TRUE(mounts.run());
    EXPECT_EQ(mounts.calls, Calls({"freeze", "a", "b", "a", "a"}));
    EXPECT_EQ(mounts.pauses, 2);
}

TEST(ReleaseTest, GivesUpOnOneThatStaysBusy) {
    FakeMounts mounts{.answers = {{"a", {EBUSY}}, {"b", {0}}}};
    EXPECT_FALSE(mounts.run(3));
    EXPECT_EQ(mounts.calls, Calls({"freeze", "a", "b", "a", "a"}));
}

TEST(ReleaseTest, NothingMountedIsFine) {
    FakeMounts mounts{.answers = {{"a", {EINVAL}}, {"b", {ENOENT}}}};
    EXPECT_TRUE(mounts.run());
    EXPECT_EQ(mounts.pauses, 0);
}

TEST(ReleaseTest, AnErrorDoesNotStopTheOther) {
    FakeMounts mounts{.answers = {{"a", {EPERM}}, {"b", {EBUSY, 0}}}};
    EXPECT_FALSE(mounts.run());
    EXPECT_EQ(mounts.calls, Calls({"freeze", "a", "b", "b"}));
}

}  // namespace
}  // namespace teestorage
