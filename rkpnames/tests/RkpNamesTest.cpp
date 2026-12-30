// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

#include <android-base/file.h>
#include <gtest/gtest.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstring>
#include <deque>
#include <fstream>
#include <regex>
#include <sstream>

#include "../KeyMintApp.h"
#include "../RkpNames.h"

using namespace rkpnames;

namespace {

const char kConfigText[] =
        "# comment\nbrand Fairphone\ndevice FP6\nproduct FP6\nmanufacturer Fairphone\n"
        "model Fairphone 6\nfactory_storage /mnt/vendor/persist/data/TJq+_\nfirmware 17.43.0\n"
        "firmware 17.48.0\n";

// As a phone lists them. The options before the dash are the mount's, those at
// the end the filesystem's.
const std::string kBefore =
        "24 1 254:5 / / ro,nodev,noatime shared:1 - erofs /dev/block/dm-5 ro,seclabel\n"
        "35 24 0:27 / /mnt rw,nosuid,nodev,noexec,relatime shared:9 - tmpfs tmpfs rw,seclabel\n"
        "88 35 8:9 / /mnt/vendor/persist rw,nosuid,nodev,noatime shared:40 - ext4 /dev/block/sda9 "
        "rw,seclabel\n";
const std::string kFolder =
        "120 88 8:9 /data/TJq+_ /mnt/vendor/persist/data/TJq+_ ro,nosuid,nodev,noexec,noatime "
        "shared:51 - ext4 /dev/block/sda9 rw,seclabel\n";
const std::string kOther =
        "121 88 8:9 /data/YZm_ /mnt/vendor/persist/data/YZm_ ro,noatime shared:52 - ext4 "
        "/dev/block/sda9 rw,seclabel\n";
const std::string kMounts = kBefore + kFolder + kOther;

// The TEE: a chain of objects that ends at KeyMint. It records each message to
// KeyMint and answers it with the next prepared status.
struct Tee {
    std::vector<std::vector<uint8_t>> messages;
    std::deque<int32_t> statuses;
    std::vector<std::string> opened;
    std::function<void()> onWrite = [] {};
    int transport = 0;
    int objects = 0;
};
Tee* gTee;

int32_t invoke(void* context, uint32_t operation, union ObjectArg* args, uint32_t counts) {
    const intptr_t level = reinterpret_cast<intptr_t>(context);
    if (operation == 0xffff) {
        --gTee->objects;
        return 0;
    }
    const auto* input = static_cast<const uint8_t*>(args[0].b.ptr);
    const std::vector<uint8_t> message(input, input + args[0].b.size);
    if (level < 3) {
        EXPECT_EQ(0x1001u, counts);
        gTee->opened.emplace_back(message.begin(), message.end());
        args[1].o = {invoke, reinterpret_cast<void*>(level + 1)};
        ++gTee->objects;
        return 0;
    }
    EXPECT_EQ(0x11u, counts);
    EXPECT_GE(static_cast<uint8_t*>(args[1].b.ptr), input + args[0].b.size);
    gTee->messages.push_back(message);
    if (message[0] == 0x0a && message[1] == 0x22) gTee->onWrite();
    if (gTee->transport != 0) return gTee->transport;
    if (gTee->statuses.empty()) return 0;  // reached, but no status written
    memcpy(args[1].b.ptr, &gTee->statuses.front(), 4);
    gTee->statuses.pop_front();
    return 0;
}

int32_t environment(struct Object* object) {
    *object = {invoke, nullptr};
    ++gTee->objects;
    return 0;
}

const std::vector<uint8_t> kVersionMessage = {0x00, 0x02, 0, 0};
const std::vector<uint8_t> kRequestMessage = {0x25, 0x31, 0,    0,    0xa2, 0x04,
                                              0x40, 0x18, 0x39, 0x41, 0x80};

class RkpNamesTest : public testing::Test {
  protected:
    void SetUp() override {
        gTee = &mTee;
        char path[] = "/tmp/rkpnames-XXXXXX";
        ASSERT_NE(nullptr, mkdtemp(path));
        mDirectory = path;
    }
    void TearDown() override {
        EXPECT_EQ(0, mTee.objects);
        for (const char* name : {"/tried", "/tried.new", "/result"}) {
            remove((mDirectory + name).c_str());
        }
        rmdir(mDirectory.c_str());
    }
    // The text without the duration, the outcome in mOutcome.
    std::string start(const std::string& state = "yellow", const std::string& release = "17.48.0") {
        std::unique_ptr<KeyMint> keyMint;
        const Result result = store(
                {state, release, mStarted, mMounts}, *parseConfig(kConfigText), Record(mDirectory),
                [&keyMint] {
                    keyMint = KeyMintWriteApp::open(environment);
                    return keyMint.get();
                },
                {[this] { return mBattery; }, [this] { return mFreeKib; },
                 [this] { return mStopping(); }});
        mOutcome = result.outcome;
        return std::regex_replace(result.text, std::regex("[0-9]+ ms"), "N ms");
    }
    std::string ask(const std::string& state = "yellow", const std::string& release = "17.48.0") {
        std::unique_ptr<KeyMintReader> keyMint;
        const Result result = check({state, release, mStarted, mMounts}, *parseConfig(kConfigText),
                                    Record(mDirectory), [&keyMint] {
                                        keyMint = KeyMintReadApp::open(environment);
                                        return keyMint.get();
                                    }, [this] { return mFreeKib; });
        mOutcome = result.outcome;
        return result.text;
    }
    std::string record() {
        std::stringstream text;
        text << std::ifstream(mDirectory + "/tried").rdbuf();
        return text.str();
    }
    void setRecord(const std::string& text) { std::ofstream(mDirectory + "/tried") << text; }
    size_t writes() {
        size_t count = 0;
        for (const auto& message : mTee.messages) count += message[0] == 0x0a && message[1] == 0x22;
        return count;
    }

    Tee mTee;
    std::string mDirectory;
    bool mStarted = true;
    std::string mMounts = kMounts;
    std::optional<int> mBattery = 30;
    std::optional<uint64_t> mFreeKib = 5120;
    std::function<bool()> mStopping = [] { return false; };
    Outcome mOutcome = Outcome::kNo;
};

TEST_F(RkpNamesTest, WritesOnceWhenNamesAreMissing) {
    // The record is complete before the write starts.
    std::string recordAtWrite;
    mTee.onWrite = [&] { recordAtWrite = record(); };
    mTee.statuses = {0, -18, 0, 0};
    EXPECT_EQ("Names stored in N ms, certificate requests work", start());
    EXPECT_EQ("17.48.0\n", recordAtWrite);
    ASSERT_EQ(4u, mTee.messages.size());
    EXPECT_EQ(kVersionMessage, mTee.messages[0]);
    EXPECT_EQ(kRequestMessage, mTee.messages[1]);
    EXPECT_EQ(kRequestMessage, mTee.messages[3]);
    const uint32_t opener = 151, interface = 150;
    ASSERT_EQ(3u, mTee.opened.size());
    EXPECT_EQ(0, memcmp(mTee.opened[0].data(), &opener, 4));
    EXPECT_EQ("keymaster64", mTee.opened[1]);
    EXPECT_EQ(0, memcmp(mTee.opened[2].data(), &interface, 4));

    EXPECT_EQ(Outcome::kWorks, mOutcome);

    // A second request finds that they work and writes nothing.
    mTee.statuses = {0, 0};
    EXPECT_EQ("Certificate requests work", start());
    EXPECT_EQ(Outcome::kWorks, mOutcome);
    // Not even if KeyMint lost them again.
    mTee.statuses = {0, -18, 0, 0};
    EXPECT_EQ("Already tried on firmware 17.48.0", start());
    EXPECT_EQ(Outcome::kNo, mOutcome);
    EXPECT_EQ(1u, writes());
}

// The message that was checked against KeyMint's code, byte for byte.
TEST_F(RkpNamesTest, NamesMessage) {
    const uint8_t expected[] =
            "\xa6\x16\x05"
            "\x3a\x6f\xff\xfd\x39\x49" "Fairphone"
            "\x3a\x6f\xff\xfd\x38\x43" "FP6"
            "\x3a\x6f\xff\xfd\x37\x43" "FP6"
            "\x3a\x6f\xff\xfd\x33\x49" "Fairphone"
            "\x3a\x6f\xff\xfd\x32\x4b" "Fairphone 6";
    EXPECT_EQ(std::vector<uint8_t>(expected, expected + sizeof(expected) - 1),
              namesMessage(*parseConfig(kConfigText)));
}

TEST_F(RkpNamesTest, NoContactOutsideYellowAndOrange) {
    for (const char* state : {"green", "red", "", "Yellow", "yellow "}) {
        EXPECT_EQ("Nothing to do in this boot state", start(state)) << state;
        EXPECT_EQ("Nothing to do in this boot state", ask(state)) << state;
    }
    EXPECT_EQ(0u, mTee.opened.size());
}

TEST_F(RkpNamesTest, NoContactOnOtherFirmware) {
    for (const char* release : {"17.49.0", "17.48", "mixed", "unknown", "none", ""}) {
        EXPECT_EQ(std::string("Firmware not listed: ") + release, start("yellow", release));
        EXPECT_EQ(std::string("Firmware not listed: ") + release, ask("yellow", release));
    }
    EXPECT_EQ(0u, mTee.opened.size());
}

TEST_F(RkpNamesTest, NoContactUnlessTheFactoryStorageIsReadOnly) {
    for (const std::string& mounts : {std::string(), kBefore, kBefore + kOther}) {
        mMounts = mounts;
        EXPECT_EQ("Factory storage not read-only", start());
        EXPECT_EQ("Factory storage not read-only", ask());
    }
    EXPECT_EQ(0u, mTee.opened.size());
    EXPECT_EQ("", record());
}

TEST_F(RkpNamesTest, NoWriteOnAnyOtherStatus) {
    // Another failure, an answer without a status.
    for (const std::deque<int32_t>& statuses :
         {std::deque<int32_t>{0, -100}, {0, 18}, {0}, {-18, -18}, {}}) {
        mTee.statuses = statuses;
        start();
        EXPECT_EQ(0u, writes());
        EXPECT_EQ("", record());
    }
    mTee.transport = -90;
    EXPECT_EQ("KeyMint version: no answer", start());
}

TEST_F(RkpNamesTest, WorkingRequestsWriteNothing) {
    mTee.statuses = {0, 0};
    EXPECT_EQ("Certificate requests work", start());
    EXPECT_EQ(Outcome::kWorks, mOutcome);
    EXPECT_EQ(0u, writes());
    EXPECT_EQ("", record());
}

// A check sends two commands and stores nothing, whatever KeyMint answers.
TEST_F(RkpNamesTest, ACheckCannotWrite) {
    for (const int32_t version : {0, -18, 1}) {
        for (const int32_t status : {0, -18, 18, -100, 1}) {
            mTee.messages.clear();
            mTee.statuses = {version, status, 0, 0, 0};
            ask();
            ASSERT_LE(mTee.messages.size(), 2u);
            for (const auto& message : mTee.messages) {
                EXPECT_TRUE(message == kVersionMessage || message == kRequestMessage);
            }
            EXPECT_EQ(version != 0 ? Outcome::kNo
                      : status == 0 ? Outcome::kWorks
                      : status == -18 ? Outcome::kNeeded : Outcome::kNo, mOutcome);
            EXPECT_NE(0, access((mDirectory + "/tried").c_str(), F_OK));
        }
    }
}

// Its connection refuses the command itself, before the TEE sees anything.
TEST_F(RkpNamesTest, AConnectionForReadingRefusesTheWrite) {
    const auto message = namesMessage(*parseConfig(kConfigText));
    const auto read = Connection::open(environment, Connection::Access::kRead);
    ASSERT_NE(nullptr, read);
    EXPECT_EQ(std::nullopt, read->send(Command::kWriteNames, message));
    EXPECT_TRUE(mTee.messages.empty());
    const auto write = Connection::open(environment, Connection::Access::kWrite);
    ASSERT_NE(nullptr, write);
    mTee.statuses = {0};
    EXPECT_EQ(0, write->send(Command::kWriteNames, message));
    EXPECT_EQ(1u, writes());
}

TEST_F(RkpNamesTest, ACheckOffersNoSecondTry) {
    setRecord("17.48.0\n");
    mTee.statuses = {0, -18};
    EXPECT_EQ("Already tried on firmware 17.48.0", ask());
    EXPECT_EQ(Outcome::kNo, mOutcome);
    // But it still says so when requests work.
    mTee.statuses = {0, 0};
    ask();
    EXPECT_EQ(Outcome::kWorks, mOutcome);
}

TEST_F(RkpNamesTest, NoWriteOnALowOrUnknownBattery) {
    using Level = std::optional<int>;
    for (const Level level : {Level(29), Level(0), Level()}) {
        mBattery = level;
        mTee.statuses = {0, -18, 0, 0};
        start();
        EXPECT_EQ(level ? Outcome::kLowBattery : Outcome::kNo, mOutcome);
        EXPECT_EQ(0u, writes());
        EXPECT_EQ("", record());
    }
}

// Nothing is sent and nothing recorded, so it works once there is room.
TEST_F(RkpNamesTest, NoWriteWithoutRoomOnPersist) {
    using Free = std::optional<uint64_t>;
    for (const std::string& old : {std::string(), std::string("17.43.0\n")}) {
        if (!old.empty()) setRecord(old);
        for (const Free free : {Free(5119), Free(0), Free()}) {
            mFreeKib = free;
            mTee.messages.clear();
            mTee.statuses = {0, -18, 0, 0};
            EXPECT_EQ("Persist has no room, names not written", start());
            EXPECT_EQ(free ? Outcome::kNoRoom : Outcome::kNo, mOutcome);
            EXPECT_EQ(2u, mTee.messages.size());
            // The check says so before the user is asked.
            mTee.statuses = {0, -18};
            EXPECT_EQ("A field is empty, but persist has no room", ask());
            EXPECT_EQ(free ? Outcome::kNoRoom : Outcome::kNo, mOutcome);
            EXPECT_EQ(0u, writes());
            EXPECT_EQ(old, record());
            EXPECT_FALSE(Record(mDirectory).tried("17.48.0"));
        }
    }
    mFreeKib = 5120;
    mTee.statuses = {0, -18};
    ask();
    EXPECT_EQ(Outcome::kNeeded, mOutcome);
    mTee.statuses = {0, -18, 0, 0};
    start();
    EXPECT_EQ(Outcome::kWorks, mOutcome);
    EXPECT_EQ(1u, writes());
}

// The names are there. What else would write to persist needs to know.
TEST_F(RkpNamesTest, WorkingRequestsOnAFullPersist) {
    for (const std::optional<uint64_t> free : {std::optional<uint64_t>(5119), {}}) {
        mFreeKib = free;
        mTee.statuses = {0, 0};
        EXPECT_EQ("Certificate requests work, but persist has no room", ask());
        EXPECT_EQ(Outcome::kWorksButNoRoom, mOutcome);
        mTee.statuses = {0, 0};
        start();
        EXPECT_EQ(Outcome::kWorks, mOutcome);
    }
    EXPECT_EQ(0u, writes());
}

// A record of a try comes first: room would change nothing.
TEST_F(RkpNamesTest, NoRoomDoesNotHideAnEarlierTry) {
    setRecord("17.48.0\n");
    mFreeKib = 0;
    mTee.statuses = {0, -18};
    EXPECT_EQ("Already tried on firmware 17.48.0", ask());
    EXPECT_EQ(Outcome::kNo, mOutcome);
    mTee.statuses = {0, -18};
    EXPECT_EQ("Already tried on firmware 17.48.0", start());
    EXPECT_EQ(Outcome::kNo, mOutcome);
}

// A shutdown that begins before the write or while the try is recorded. Nothing
// was sent, so a later request may try again.
TEST_F(RkpNamesTest, NoWriteOnceAShutdownBegins) {
    for (const std::string& old : {std::string(), std::string("17.43.0\n")}) {
        for (const int from : {1, 2}) {
            if (!old.empty()) setRecord(old);
            int looks = 0;
            mStopping = [&] { return ++looks >= from; };
            mTee.statuses = {0, -18, 0, 0};
            EXPECT_EQ("Shutting down, names not written", start());
            EXPECT_EQ(from, looks);
            EXPECT_EQ(0u, writes());
            EXPECT_EQ(old, record());
            EXPECT_FALSE(Record(mDirectory).tried("17.48.0"));
        }
    }
    mStopping = [] { return false; };
    mTee.statuses = {0, -18, 0, 0};
    start();
    EXPECT_EQ(1u, writes());
}

// Before Android has started, an update and with it the record could be undone.
TEST_F(RkpNamesTest, NoWriteWhileAndroidStarts) {
    mStarted = false;
    mTee.statuses = {0, -18, 0, 0};
    EXPECT_EQ("Android is still starting, names not written", start());
    EXPECT_EQ(Outcome::kNo, mOutcome);
    EXPECT_TRUE(mTee.opened.empty());
    EXPECT_EQ("", record());
    EXPECT_EQ("A field is empty", ask());
    mStarted = true;
    mTee.statuses = {0, -18, 0, 0};
    start();
    EXPECT_EQ(1u, writes());
}

TEST(ParseTest, NumbersAndPercent) {
    for (const char* text : {"1", "0", "123456789"}) EXPECT_TRUE(validNumber(text)) << text;
    for (const char* text : {"", "-1", "1 2", "1\n", "a", "1234567890"}) {
        EXPECT_FALSE(validNumber(text)) << text;
    }
    EXPECT_EQ(57, parsePercent("57\n"));
    EXPECT_EQ(100, parsePercent("100"));
    EXPECT_EQ(0, parsePercent("0\n"));
    for (const char* text : {"", "\n", "101", "1000", "-5", "5 ", "x"}) {
        EXPECT_EQ(std::nullopt, parsePercent(text)) << text;
    }
}

TEST(ParseTest, UsableSpace) {
    struct statvfs persist = {};
    persist.f_bsize = 1024;  // not the unit of the counts
    persist.f_frsize = 4096;
    persist.f_blocks = 8192;
    persist.f_bfree = 2000;  // includes what is kept for root
    persist.f_bavail = 1280;
    persist.f_files = 8192;
    persist.f_ffree = 8000;
    persist.f_favail = 128;
    EXPECT_EQ(5120u, usableKib(persist));
    persist.f_bavail = 1279;
    EXPECT_EQ(5116u, usableKib(persist));
    persist.f_favail = 127;
    EXPECT_EQ(0u, usableKib(persist));
    persist.f_favail = 8000;
    persist.f_flag = ST_NOSUID;
    EXPECT_EQ(5116u, usableKib(persist));
    persist.f_flag = ST_NOSUID | ST_RDONLY;
    EXPECT_EQ(std::nullopt, usableKib(persist));
}

TEST(ParseTest, Words) {
    EXPECT_STREQ("works", word(Outcome::kWorks));
    EXPECT_STREQ("works-full", word(Outcome::kWorksButNoRoom));
    EXPECT_STREQ("needed", word(Outcome::kNeeded));
    EXPECT_STREQ("full", word(Outcome::kNoRoom));
    EXPECT_STREQ("battery", word(Outcome::kLowBattery));
    EXPECT_STREQ("no", word(Outcome::kNo));
}

// Another field than the names was empty.
TEST_F(RkpNamesTest, AWriteThatDoesNotHelpIsNotRepeated) {
    mTee.statuses = {0, -18, 0, -18};
    EXPECT_EQ("Names stored in N ms, certificate requests still fail: status -18", start());
    EXPECT_EQ(Outcome::kNo, mOutcome);
    mTee.statuses = {0, -18, 0, 0};
    EXPECT_EQ("Already tried on firmware 17.48.0", start());
    EXPECT_EQ(1u, writes());
}

TEST_F(RkpNamesTest, KeepsTheLastResult) {
    Record(mDirectory).keepResult("first");
    Record(mDirectory).keepResult("second");
    std::stringstream text;
    text << std::ifstream(mDirectory + "/result").rdbuf();
    EXPECT_EQ("second\n", text.str());
    EXPECT_FALSE(Record(mDirectory).tried("17.48.0"));
}

TEST_F(RkpNamesTest, NoWriteWithoutKeyMint) {
    EXPECT_EQ("Cannot reach KeyMint",
              store({"yellow", "17.48.0", true, kMounts}, *parseConfig(kConfigText), Record(mDirectory),
                    [] { return nullptr; }, {[] { return 100; }, [] { return 5120; }, [] { return false; }})
                      .text);
}

TEST_F(RkpNamesTest, NoWriteWithoutARecord) {
    ASSERT_EQ(0, mkdir((mDirectory + "/tried.new").c_str(), 0700));
    mTee.statuses = {0, -18, 0, 0};
    EXPECT_EQ("Cannot record the write, names not written", start());
    EXPECT_EQ(0u, writes());
    rmdir((mDirectory + "/tried.new").c_str());
}

TEST_F(RkpNamesTest, AFailedWriteIsNotRepeated) {
    mTee.statuses = {0, -18, -30, -18};
    EXPECT_EQ("Names not stored: status -30 after N ms, certificate request: status -18", start());
    mTee.statuses = {0, -18, 0, 0};
    EXPECT_EQ("Already tried on firmware 17.48.0", start());
    EXPECT_EQ(1u, writes());
}

TEST_F(RkpNamesTest, OneTryForEachFirmware) {
    setRecord("17.43.0\n");
    mTee.statuses = {0, -18, 0, 0};
    start();
    EXPECT_EQ(1u, writes());
    EXPECT_EQ("17.43.0\n17.48.0\n", record());
}

TEST_F(RkpNamesTest, ADamagedRecordCountsAsTried) {
    for (const char* text : {"17.4", "\n17.48.0", "17.48.0"}) {
        setRecord(text);
        EXPECT_TRUE(Record(mDirectory).tried("17.48.0")) << text;
    }
    std::ofstream(mDirectory + "/tried", std::ios::trunc).close();
    EXPECT_TRUE(Record(mDirectory).tried("17.48.0"));
    setRecord(std::string(5000, '\n'));
    EXPECT_TRUE(Record(mDirectory).tried("17.48.0"));
}

TEST(MountTest, OnlyTheFolderOnItselfReadOnlyCounts) {
    const std::string folder = "/mnt/vendor/persist/data/TJq+_";
    const auto with = [&](const std::string& from, const std::string& to) {
        std::string line = kFolder;
        line.replace(line.find(from), from.size(), to);
        return isMountedReadOnly(kBefore + line, folder);
    };
    EXPECT_TRUE(isMountedReadOnly(kMounts, folder));
    EXPECT_TRUE(isMountedReadOnly(kMounts, "/mnt/vendor/persist/data/YZm_"));
    // Its twin, a parent and a longer name have no mount.
    EXPECT_FALSE(isMountedReadOnly(kMounts, folder + "Alt"));
    EXPECT_FALSE(isMountedReadOnly(kMounts, "/mnt/vendor/persist/data"));
    EXPECT_FALSE(isMountedReadOnly(kMounts, "/mnt/vendor/persist"));
    // Writable, although the filesystem or another option says ro.
    EXPECT_FALSE(with(" ro,nosuid", " rw,nosuid"));
    EXPECT_FALSE(with(" ro,nosuid", " rw,errors=remount-ro,nosuid"));
    EXPECT_FALSE(isMountedReadOnly(
            kBefore + "120 88 8:9 /data/TJq+_ " + folder + " rw - ext4 /dev/block/sda9 ro\n", folder));
    // Something else on the folder: another folder, another filesystem.
    EXPECT_FALSE(with("8:9 /data/TJq+_", "8:9 /data/YZm_"));
    EXPECT_FALSE(with("8:9 /data/TJq+_", "8:9 /"));
    EXPECT_FALSE(with("8:9", "0:27"));
    // A second mount on it, and one further up that came later.
    EXPECT_FALSE(isMountedReadOnly(kMounts + "130 120 0:99 / " + folder + " ro - tmpfs tmpfs ro\n",
                                   folder));
    EXPECT_FALSE(isMountedReadOnly(kMounts + "130 88 8:9 / /mnt/vendor/persist rw - ext4 x rw\n",
                                   folder));
    EXPECT_FALSE(isMountedReadOnly(
            kMounts + "130 88 8:9 /data /mnt/vendor/persist/data rw - ext4 x rw\n", folder));
    // A writable one listed before it, as if it lay beneath.
    EXPECT_FALSE(isMountedReadOnly(
            kBefore + "119 88 8:9 /data/TJq+_ " + folder + " rw - ext4 x rw\n" + kFolder, folder));
    // One inside it, before or after.
    const std::string inside = "130 120 8:9 /x " + folder + "/index rw - ext4 x rw\n";
    EXPECT_FALSE(isMountedReadOnly(kMounts + inside, folder));
    EXPECT_FALSE(isMountedReadOnly(inside + kMounts, folder));
    EXPECT_TRUE(isMountedReadOnly(
            kMounts + "130 88 8:9 /x " + folder + "Alt/index rw - ext4 x rw\n", folder));
    // One next to it with the start of its name changes nothing.
    EXPECT_TRUE(isMountedReadOnly(
            kMounts + "130 88 8:9 /x /mnt/vendor/persist/data/TJq rw - ext4 x rw\n", folder));
    // persist shows only a part of its filesystem, so the folder is another one.
    EXPECT_FALSE(isMountedReadOnly(
            "88 35 8:9 /part /mnt/vendor/persist rw - ext4 /dev/block/sda9 rw\n" + kFolder, folder));
    // Cut short.
    EXPECT_FALSE(isMountedReadOnly(kBefore + "120 88 8:9 /data/TJq+_ " + folder, folder));
    EXPECT_FALSE(isMountedReadOnly("", folder));
}

TEST(ConfigTest, RefusesAnythingUnclear) {
    const std::string good = kConfigText;
    ASSERT_TRUE(parseConfig(good));
    const auto with = [&](const std::string& from, const std::string& to) {
        std::string text = good;
        text.replace(text.find(from), from.size(), to);
        return parseConfig(text);
    };
    EXPECT_FALSE(parseConfig(""));
    EXPECT_FALSE(parseConfig(good.substr(0, good.size() - 1)));
    EXPECT_FALSE(parseConfig(good + "brand Fairphone\n"));
    EXPECT_FALSE(parseConfig(good + "serial 1\n"));
    EXPECT_FALSE(parseConfig(good + "firmware 17.48.0\n"));
    EXPECT_FALSE(parseConfig(good + "\n"));
    EXPECT_FALSE(with("model Fairphone 6\n", ""));
    EXPECT_FALSE(with("model Fairphone 6", "model "));
    EXPECT_FALSE(with("model Fairphone 6", "model Fairphone 6 "));
    EXPECT_FALSE(with("model Fairphone 6", "model Fairphone\t6"));
    EXPECT_FALSE(with("model Fairphone 6", "model " + std::string(24, 'a')));
    EXPECT_TRUE(with("model Fairphone 6", "model " + std::string(23, 'a')));
    EXPECT_FALSE(with("firmware 17.43.0\nfirmware 17.48.0\n", ""));
    const std::string storage = "factory_storage /mnt/vendor/persist/data/TJq+_\n";
    EXPECT_EQ("/mnt/vendor/persist/data/TJq+_", parseConfig(good)->factoryStorage);
    EXPECT_FALSE(with(storage, ""));
    EXPECT_FALSE(with(storage, storage + storage));
    for (const std::string path : {"", "/", "data", "/a/", "/a b", "/a\\040b"}) {
        EXPECT_FALSE(with(storage, "factory_storage " + path + "\n")) << path;
    }
    EXPECT_FALSE(with(storage, "factory_storage /" + std::string(255, 'a') + "\n"));
    for (const char* release : {"17.43", "17..43", "17.43.0.1", "17.43.x", "17.43.000000", ".1.1"}) {
        EXPECT_FALSE(with("17.43.0", release)) << release;
    }
}

TEST(ConfigTest, ShippedFileIsValid) {
    std::ifstream file(android::base::GetExecutableDirectory() + "/rkp-names.conf");
    std::stringstream text;
    text << file.rdbuf();
    const auto config = parseConfig(text.str());
    ASSERT_TRUE(config);
    EXPECT_EQ(namesMessage(*parseConfig(kConfigText)), namesMessage(*config));
    EXPECT_EQ("/mnt/vendor/persist/data/TJq45N+u6MraYnDpdwX1NxrT78vPZnNjedz4cUqkEMs_",
              config->factoryStorage);
}

}  // namespace
