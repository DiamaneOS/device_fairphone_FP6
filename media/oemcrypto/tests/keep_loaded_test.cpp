// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

#include "keep_loaded.h"

#include <gtest/gtest.h>

using fp6oemcrypto::KeepLoaded;
using fp6oemcrypto::kInitFailed;
using fp6oemcrypto::kSuccess;
using fp6oemcrypto::Stock;

namespace {

// The stock library and its trusted application. Like the real one it refuses
// to create a usage table while it holds one, and writes at every start.
struct Fake {
    int starts = 0;
    int stops = 0;
    bool up = false;
    bool answers = true;
    bool table = false;
    bool held = false;
    bool canHold = true;
    int sessionResult = kSuccess;
    int initResult = kSuccess;
    int loadResult = kSuccess;
    static constexpr int kShortBuffer = 7;
    static constexpr int kRefused = 28;
} gFake;

int Initialize() {
    gFake.starts++;
    if (gFake.initResult == kSuccess) {
        gFake.up = true;
        gFake.answers = true;
    }
    return gFake.initResult;
}
int Terminate() {
    gFake.stops++;
    gFake.up = false;
    gFake.table = false;
    return kSuccess;
}
int GetRandom(uint8_t* data, size_t length) {
    if (!gFake.up || !gFake.answers) return 19;
    for (size_t i = 0; i < length; i++) data[i] = 4;
    return kSuccess;
}
int Create(uint8_t* header, size_t* length) {
    if (header == nullptr || *length < 8) {
        *length = 8;
        return Fake::kShortBuffer;
    }
    if (gFake.table) return Fake::kRefused;
    gFake.table = true;
    return kSuccess;
}
int Load(const uint8_t*, size_t) {
    if (gFake.loadResult == kSuccess) gFake.table = true;
    return gFake.loadResult;
}

int OpenSession(uint32_t* session) {
    *session = 5;
    return gFake.sessionResult;
}
bool Hold() {
    gFake.held = gFake.canHold;
    return gFake.held;
}
void Release() {
    gFake.held = false;
}

class KeepLoadedTest : public ::testing::Test {
  protected:
    void SetUp() override { gFake = Fake(); }
    int create() {
        size_t length = 0;
        EXPECT_EQ(Fake::kShortBuffer, library.createUsageTable(nullptr, &length));
        uint8_t header[8];
        return library.createUsageTable(header, &length);
    }
    KeepLoaded library{
            Stock{Initialize, Terminate, GetRandom, OpenSession, Create, Load, Hold, Release}};
    uint32_t session = 0;
    const uint8_t kHeader[8] = {};
};

TEST_F(KeepLoadedTest, StartsOnceForAnyNumberOfUses) {
    for (int i = 0; i < 5; i++) {
        EXPECT_EQ(kSuccess, library.initialize());
        EXPECT_EQ(kSuccess, library.loadUsageTable(kHeader, sizeof(kHeader)));
        EXPECT_EQ(kSuccess, library.openSession(&session));
        EXPECT_EQ(5u, session);
        EXPECT_EQ(kSuccess, library.terminate());
        EXPECT_TRUE(gFake.held);
    }
    EXPECT_EQ(1, gFake.starts);
    EXPECT_EQ(0, gFake.stops);
}

TEST_F(KeepLoadedTest, ANewTableDoesNotEndIt) {
    EXPECT_EQ(kSuccess, library.initialize());
    EXPECT_EQ(kSuccess, create());
    EXPECT_EQ(kSuccess, library.terminate());
    EXPECT_EQ(kSuccess, library.initialize());
    EXPECT_EQ(1, gFake.starts);
    EXPECT_EQ(0, gFake.stops);
}

TEST_F(KeepLoadedTest, StartsAgainIfTheTrustedAppStopped) {
    EXPECT_EQ(kSuccess, library.initialize());
    EXPECT_EQ(kSuccess, library.terminate());
    gFake.answers = false;
    EXPECT_EQ(kSuccess, library.initialize());
    EXPECT_EQ(2, gFake.starts);
    EXPECT_EQ(1, gFake.stops);
    EXPECT_EQ(kSuccess, library.terminate());
    EXPECT_EQ(kSuccess, library.initialize());
    EXPECT_EQ(2, gFake.starts);
}

// The service closes everything after an error and expects a fresh start.
TEST_F(KeepLoadedTest, EndsAsStockIfTheTrustedAppStoppedDuringUse) {
    EXPECT_EQ(kSuccess, library.initialize());
    EXPECT_EQ(kSuccess, library.terminate());
    EXPECT_EQ(kSuccess, library.initialize());
    gFake.answers = false;
    EXPECT_EQ(kSuccess, library.terminate());
    EXPECT_EQ(1, gFake.stops);
    EXPECT_FALSE(gFake.held);
}

TEST_F(KeepLoadedTest, EndsAsStockIfTheLastSessionFailedToOpen) {
    EXPECT_EQ(kSuccess, library.initialize());
    gFake.sessionResult = 31;
    EXPECT_EQ(31, library.openSession(&session));
    EXPECT_EQ(kSuccess, library.terminate());
    EXPECT_EQ(1, gFake.stops);
    EXPECT_FALSE(gFake.held);

    // One that opens later shows that it works again.
    EXPECT_EQ(kSuccess, library.initialize());
    EXPECT_EQ(31, library.openSession(&session));
    gFake.sessionResult = kSuccess;
    EXPECT_EQ(kSuccess, library.openSession(&session));
    EXPECT_EQ(kSuccess, library.terminate());
    EXPECT_EQ(1, gFake.stops);
    EXPECT_TRUE(gFake.held);
}

// Kept without staying loaded, its state would be lost with the library.
TEST_F(KeepLoadedTest, EndsAsStockIfItCannotStayLoaded) {
    gFake.canHold = false;
    EXPECT_EQ(kSuccess, library.initialize());
    EXPECT_EQ(kSuccess, library.terminate());
    EXPECT_EQ(1, gFake.stops);
    EXPECT_EQ(kSuccess, library.initialize());
    EXPECT_EQ(2, gFake.starts);
}

// The table file is damaged: load fails, and create is refused if an earlier
// table is still held. The next use has to start clean, as with stock.
TEST_F(KeepLoadedTest, AFailedTableEndsItSoTheNextUseWorks) {
    EXPECT_EQ(kSuccess, library.initialize());
    EXPECT_EQ(kSuccess, library.loadUsageTable(kHeader, sizeof(kHeader)));
    EXPECT_EQ(kSuccess, library.terminate());

    EXPECT_EQ(kSuccess, library.initialize());
    gFake.loadResult = 30;
    EXPECT_EQ(30, library.loadUsageTable(kHeader, sizeof(kHeader)));
    EXPECT_EQ(Fake::kRefused, create());
    EXPECT_EQ(kSuccess, library.terminate());
    EXPECT_EQ(1, gFake.stops);
    EXPECT_FALSE(gFake.held);

    EXPECT_EQ(kSuccess, library.initialize());
    EXPECT_EQ(kSuccess, create());
    EXPECT_EQ(2, gFake.starts);
    EXPECT_EQ(kSuccess, library.terminate());
    EXPECT_EQ(1, gFake.stops);
}

TEST_F(KeepLoadedTest, AFailedStartIsReportedAndNotKept) {
    gFake.initResult = 28;
    EXPECT_EQ(28, library.initialize());
    EXPECT_EQ(kSuccess, library.terminate());
    EXPECT_EQ(1, gFake.stops);
    gFake.initResult = kSuccess;
    EXPECT_EQ(kSuccess, library.initialize());
    EXPECT_EQ(2, gFake.starts);
}

// A second Initialize without a Terminate in between goes to stock, which
// decides itself.
TEST_F(KeepLoadedTest, InitializeWithoutTerminateIsTheStockOne) {
    EXPECT_EQ(kSuccess, library.initialize());
    EXPECT_EQ(kSuccess, library.initialize());
    EXPECT_EQ(2, gFake.starts);
    EXPECT_EQ(0, gFake.stops);
}

TEST_F(KeepLoadedTest, WithoutTheStockLibraryTheServiceFallsBack) {
    KeepLoaded missing{Stock{}};
    size_t length = 0;
    EXPECT_EQ(kInitFailed, missing.initialize());
    EXPECT_EQ(kInitFailed, missing.openSession(&session));
    EXPECT_EQ(kInitFailed, missing.createUsageTable(nullptr, &length));
    EXPECT_EQ(kInitFailed, missing.loadUsageTable(kHeader, sizeof(kHeader)));
    EXPECT_EQ(kSuccess, missing.terminate());
    EXPECT_EQ(0, gFake.starts);
}

}  // namespace
