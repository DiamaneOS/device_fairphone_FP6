// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

#include <unistd.h>

#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <android-base/file.h>
#include <gtest/gtest.h>

#include "LeftoverPrints.h"

namespace fp6 {
namespace {

using Ids = std::vector<uint32_t>;

// Keeps prints per user and path, as the trusted app does.
struct FakeModule {
    fingerprint_device_t device = {};
    LeftoverPrints* leftovers = nullptr;
    std::map<std::pair<uint32_t, std::string>, Ids> prints;
    uint32_t user = UINT32_MAX;
    std::string path;
    std::vector<std::string> calls;  // set_active_group and remove
    int selects = 0;
    bool slashIgnored = false;       // both spellings are one group
    int failSelect = 0;              // number of the call that fails
    int lostSelect = 0;              // number of the call that returns 0 without a switch
    std::set<uint32_t> stuck;        // ids that can't be removed
    std::set<uint32_t> goneWithError;  // ids whose removal reports an error all the same
    unsigned secondsLeft = 0;        // of the time limit, at the last removal
    int enumerations = 0;
    int failEnumerate = 0;           // number of the call that fails
};
FakeModule* gModule;

int fakeSetActiveGroup(fingerprint_device_t*, uint32_t gid, const char* path) {
    auto& m = *gModule;
    m.calls.push_back("select " + std::to_string(gid) + " " + path);
    m.selects++;
    if (m.selects == m.failSelect) return -1;
    if (m.selects == m.lostSelect) return 0;
    if (gid == m.user) return 0;  // whatever the path
    m.user = gid;
    m.path = path;
    if (m.slashIgnored && m.path.ends_with('/')) m.path.pop_back();
    return 0;
}

int fakeEnumerate(fingerprint_device_t*) {
    auto& m = *gModule;
    fingerprint_msg_t msg = {};
    msg.type = FINGERPRINT_TEMPLATE_ENUMERATING;
    const Ids ids = m.prints[{m.user, m.path}];
    const bool fail = ++m.enumerations == m.failEnumerate;
    if (ids.empty() || fail) {
        EXPECT_TRUE(m.leftovers->onMessage(&msg));
        return fail ? -1 : 0;
    }
    for (size_t i = 0; i < ids.size(); i++) {
        msg.data.enumerated.finger = {.gid = m.user, .fid = ids[i]};
        msg.data.enumerated.remaining_templates = ids.size() - i - 1;
        EXPECT_TRUE(m.leftovers->onMessage(&msg));
    }
    return 0;
}

int fakeRemove(fingerprint_device_t*, uint32_t gid, uint32_t fid) {
    auto& m = *gModule;
    m.calls.push_back("remove " + std::to_string(gid) + " " + std::to_string(fid));
    m.secondsLeft = alarm(0);
    alarm(m.secondsLeft);
    fingerprint_msg_t msg = {};
    if (m.goneWithError.contains(fid)) std::erase(m.prints[{m.user, m.path}], fid);
    if (gid != m.user || m.stuck.contains(fid) || m.goneWithError.contains(fid)) {
        msg.type = FINGERPRINT_ERROR;
        msg.data.error = FINGERPRINT_ERROR_UNABLE_TO_REMOVE;
        EXPECT_TRUE(m.leftovers->onMessage(&msg));
        return -1;
    }
    std::erase(m.prints[{m.user, m.path}], fid);
    msg.type = FINGERPRINT_TEMPLATE_REMOVED;
    msg.data.removed.finger = {.gid = gid, .fid = fid};
    EXPECT_TRUE(m.leftovers->onMessage(&msg));
    return 0;
}

class LeftoverPrintsTest : public ::testing::Test {
  protected:
    void SetUp() override {
        gModule = &mModule;
        mModule.device.set_active_group = fakeSetActiveGroup;
        mModule.device.enumerate = fakeEnumerate;
        mModule.device.remove = fakeRemove;
        mModule.prints = {{{0, kMain}, {1, 2}},
                          {{0, kMain + "/"}, {3, 4}},
                          {{10, kSecond}, {5}},
                          {{10, kSecond + "/"}, {6}}};
    }
    void TearDown() override { gModule = nullptr; }

    // Each start is a new process.
    bool start() {
        mLeftovers = std::make_unique<LeftoverPrints>(&mModule.device);
        mModule.leftovers = mLeftovers.get();
        mModule.user = UINT32_MAX;
        mModule.calls.clear();
        mModule.selects = mModule.enumerations = 0;
        return mLeftovers->removeOnce(mMarker);
    }
    std::string marker() {
        std::string content;
        ::android::base::ReadFileToString(mMarker, &content);
        return content;
    }
    void expectOwnPrintsKept() {
        EXPECT_EQ((mModule.prints[{0, kMain}]), (Ids{1, 2}));
        EXPECT_EQ((mModule.prints[{10, kSecond}]), (Ids{5}));
    }
    bool removeCalled() {
        for (const auto& call : mModule.calls)
            if (call.starts_with("remove")) return true;
        return false;
    }

    const std::string kMain = printGroup(0);
    const std::string kSecond = printGroup(10);
    TemporaryDir mDir;
    const std::string mMarker = std::string(mDir.path) + "/marker";
    FakeModule mModule;
    std::unique_ptr<LeftoverPrints> mLeftovers;
};

TEST_F(LeftoverPrintsTest, RemovesLeftoversOnceAndKeepsOwnPrints) {
    EXPECT_TRUE(start());
    expectOwnPrintsKept();
    EXPECT_TRUE((mModule.prints[{0, kMain + "/"}].empty()));
    EXPECT_TRUE((mModule.prints[{10, kSecond + "/"}].empty()));
    EXPECT_EQ(mModule.user, 0u);
    EXPECT_EQ(mModule.path, "/data/vendor_de/0/fpdata");
    EXPECT_EQ(marker(), "3");

    EXPECT_TRUE(start());
    EXPECT_EQ(mModule.calls, std::vector<std::string>{});
}

TEST_F(LeftoverPrintsTest, SelectsAnotherUserEveryTime) {
    start();
    std::string previous;
    for (const auto& call : mModule.calls) {
        if (!call.starts_with("select")) continue;
        const std::string user = call.substr(0, call.find('/'));
        EXPECT_NE(user, previous);
        previous = user;
    }
    EXPECT_EQ(mModule.calls.back(), "select 0 /data/vendor_de/0/fpdata");
}

TEST_F(LeftoverPrintsTest, KeepsPrintsListedUnderBothSpellings) {
    mModule.slashIgnored = true;
    EXPECT_TRUE(start());
    EXPECT_FALSE(removeCalled());
    expectOwnPrintsKept();
}

TEST_F(LeftoverPrintsTest, RetriesFailedRemovalThreeTimes) {
    mModule.stuck = {3};
    for (const char* attempts : {"1", "2", "3"}) {
        EXPECT_TRUE(start());
        EXPECT_EQ(marker(), attempts);
        EXPECT_EQ((mModule.prints[{0, kMain + "/"}]), (Ids{3}));
    }
    EXPECT_TRUE(start());
    EXPECT_EQ(mModule.calls, std::vector<std::string>{});
    expectOwnPrintsKept();
}

TEST_F(LeftoverPrintsTest, FinishesAfterErrorsForRemovedPrints) {
    // The trusted app deletes the print, then fails to update its records.
    mModule.goneWithError = {3, 4, 6};
    EXPECT_TRUE(start());
    EXPECT_EQ(marker(), "1");
    EXPECT_TRUE(start());
    EXPECT_EQ(marker(), "3");
    expectOwnPrintsKept();
}

TEST_F(LeftoverPrintsTest, LimitsTheTimeOfTheWorkOnly) {
    EXPECT_TRUE(start());
    EXPECT_GT(mModule.secondsLeft, 0u);
    EXPECT_EQ(alarm(0), 0u);
}

TEST_F(LeftoverPrintsTest, RemovesNothingIfOwnPrintsAreUnknown) {
    mModule.failEnumerate = 2;
    EXPECT_TRUE(start());
    EXPECT_FALSE(removeCalled());
    EXPECT_EQ(mModule.path, kMain);
    EXPECT_EQ(marker(), "1");

    // User 10 is not switched to, so the main user's prints are listed again.
    mModule.failEnumerate = 0;
    mModule.lostSelect = 2;
    EXPECT_TRUE(start());
    EXPECT_FALSE(removeCalled());
    EXPECT_EQ(marker(), "2");
}

TEST_F(LeftoverPrintsTest, ReportsMainUserNotSelected) {
    // The step after the main user's leftovers fails, so the module ignores
    // the last call. Without prints of its own the group looks right.
    mModule.failSelect = 13;
    mModule.prints.clear();
    EXPECT_FALSE(start());
    EXPECT_EQ(marker(), "1");
}

TEST_F(LeftoverPrintsTest, ReportsFailedListOfMainUsersLeftovers) {
    // The same, with a list that fails once after the switch.
    mModule.failEnumerate = 12;
    mModule.prints.clear();
    EXPECT_FALSE(start());
    EXPECT_EQ(mModule.path, kMain + "/");
    EXPECT_EQ(marker(), "1");
    EXPECT_FALSE(removeCalled());

    mModule.failEnumerate = 0;
    EXPECT_TRUE(start());
    EXPECT_EQ(mModule.path, kMain);
    EXPECT_EQ(marker(), "3");
}

TEST_F(LeftoverPrintsTest, TriesOncePerStart) {
    mModule.stuck = {3};
    EXPECT_TRUE(start());
    mModule.calls.clear();
    EXPECT_TRUE(mLeftovers->removeOnce(mMarker));  // user 0 comes back
    EXPECT_EQ(mModule.calls, std::vector<std::string>{});
    EXPECT_EQ(marker(), "1");
}

TEST_F(LeftoverPrintsTest, ReportsSwitchBackThatDidNothing) {
    mModule.lostSelect = 23;
    EXPECT_FALSE(start());
}

TEST_F(LeftoverPrintsTest, DoesNothingWithoutMarker) {
    LeftoverPrints missing(&mModule.device);
    EXPECT_TRUE(missing.removeOnce(std::string(mDir.path) + "/missing/marker"));
    ASSERT_TRUE(::android::base::WriteStringToFile("x", mMarker));
    EXPECT_TRUE(start());
    EXPECT_EQ(mModule.calls, std::vector<std::string>{});
}

TEST_F(LeftoverPrintsTest, LeavesOtherMessagesToTheSession) {
    fingerprint_msg_t msg = {};
    msg.type = FINGERPRINT_TEMPLATE_REMOVED;
    EXPECT_TRUE(start());
    EXPECT_FALSE(mLeftovers->onMessage(&msg));
}

}  // namespace
}  // namespace fp6
