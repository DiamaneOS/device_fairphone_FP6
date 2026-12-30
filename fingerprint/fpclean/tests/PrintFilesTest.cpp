// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <functional>
#include <map>
#include <string>

#include <android-base/file.h>
#include <gtest/gtest.h>

#include "PrintFiles.h"

namespace fpclean {
namespace {

using Files = std::map<std::string, off_t>;  // name and size

// Sizes seen on a phone.
constexpr off_t kPrint = 740996;
constexpr off_t kSmallestPrint = 131072;
constexpr off_t kRecord = 8192;
constexpr off_t kIndex = 1588;

class PrintFilesTest : public testing::Test {
  protected:
    void SetUp() override {
        ASSERT_EQ(mkdir(store.c_str(), 0700), 0);
        ASSERT_EQ(mkdir(data.c_str(), 0700), 0);
        ASSERT_EQ(mkdir(marker.c_str(), 0700), 0);
    }

    void add(const std::string& folder, const Files& files) {
        mkdir((store + "/" + folder).c_str(), 0700);
        for (const auto& [name, size] : files) {
            const std::string path = store + "/" + folder + "/" + name;
            ASSERT_TRUE(::android::base::WriteStringToFile("", path));
            ASSERT_EQ(truncate(path.c_str(), size), 0);
        }
    }

    Files list(const std::string& folder) {
        Files files;
        DIR* dir = opendir((store + "/" + folder).c_str());
        if (dir == nullptr) return files;
        while (const dirent* entry = readdir(dir)) {
            struct stat st;
            const std::string name = entry->d_name;
            if (name == "." || name == "..") continue;
            if (lstat((store + "/" + folder + "/" + name).c_str(), &st) == 0)
                files[name] = st.st_size;
        }
        closedir(dir);
        return files;
    }

    // The index of a folder, last written at the time given.
    void addIndex(const std::string& folder, time_t written) {
        add(folder, {{folder, kIndex}});
        const struct timespec times[2] = {{written, 0}, {written, 0}};
        const std::string path = store + "/" + folder + "/" + folder;
        ASSERT_EQ(utimensat(AT_FDCWD, path.c_str(), times, 0), 0);
    }

    void emptyData() { ASSERT_EQ(rmdir(marker.c_str()), 0); }

    void cleanUp(const std::string& dataMarker) {
        fpclean::cleanUp(dataMarker, store, [this](const char* path, struct statvfs* answer) {
            EXPECT_EQ(path, store);
            onRead();
            *answer = space;
            return readFails ? -1 : 0;
        });
    }

    // persist without room: the 244 free blocks are kept for root.
    static struct statvfs full() {
        struct statvfs space = {};
        space.f_frsize = 4096;
        space.f_blocks = 7000;
        space.f_bfree = 244;
        space.f_files = 8192;
        space.f_ffree = space.f_favail = 7900;
        return space;
    }

    // The least that is enough.
    static struct statvfs enough() {
        struct statvfs space = full();
        space.f_bavail = 1280;
        space.f_ffree = space.f_favail = 128;
        return space;
    }

    struct statvfs space = full();
    bool readFails = false;
    std::function<void()> onRead = [] {};

    TemporaryDir tmp;
    const std::string store = std::string(tmp.path) + "/data";
    const std::string data = std::string(tmp.path) + "/vendor";
    const std::string marker = data + "/tzstorage";
};

TEST_F(PrintFilesTest, KeepsAllButPrints) {
    const std::string index = kOtherFolder;
    const Files kept = {{index, kIndex}, {index + ".bak", kIndex},  {"token", kRecord},
                        {"token.bak", 4096}, {"vTable", 593},       {"odd", 100 * 1024 - 1}};
    add(kOtherFolder, kept);
    add(kOtherFolder, {{"print", kPrint},
                       {"print.bak", kPrint / 2},
                       {"smallest", kSmallestPrint},
                       {"smallBackup", kPrint},
                       {"smallBackup.bak", 4096},
                       {"emptied", 4096},
                       {"emptied.bak", kPrint},
                       {"backupOnly.bak", kPrint}});
    emptyData();
    cleanUp(marker);
    EXPECT_EQ(list(kOtherFolder), kept);
}

TEST_F(PrintFilesTest, KeepsPrintsInUseOnAnUpdate) {
    const Files prints = {{"print", kPrint}, {"print.bak", 4096}};
    add(kOtherFolder, prints);
    add(kGreenFolder, prints);
    addIndex(kGreenFolder, 1000);
    addIndex(kOtherFolder, 1001);
    const Files files = list(kOtherFolder);
    cleanUp(marker);
    EXPECT_EQ(list(kOtherFolder), files);
    EXPECT_EQ(list(kGreenFolder), (Files{{kGreenFolder, kIndex}}));
}

TEST_F(PrintFilesTest, KeepsAllIfTheGreenFolderMayBeInUse) {
    const Files prints = {{"print", kPrint}, {"print.bak", 4096}};
    add(kOtherFolder, prints);
    add(kGreenFolder, prints);
    cleanUp(marker);  // no index
    EXPECT_EQ(list(kGreenFolder), prints);
    addIndex(kOtherFolder, 1000);
    cleanUp(marker);  // one index
    EXPECT_EQ(list(kGreenFolder), prints);
    addIndex(kGreenFolder, 1000);
    const Files green = list(kGreenFolder);
    const Files other = list(kOtherFolder);
    cleanUp(marker);  // the same time
    addIndex(kGreenFolder, 1001);
    cleanUp(marker);
    EXPECT_EQ(list(kGreenFolder), green);
    EXPECT_EQ(list(kOtherFolder), other);
}

TEST_F(PrintFilesTest, DeletesPrintsInBothFoldersOnTheFirstStartIfFull) {
    const Files prints = {{"print", kPrint}, {"print.bak", 4096}};
    add(kOtherFolder, prints);
    add(kGreenFolder, prints);
    addIndex(kGreenFolder, 1001);
    addIndex(kOtherFolder, 1000);
    emptyData();
    cleanUp(marker);
    EXPECT_EQ(list(kGreenFolder), (Files{{kGreenFolder, kIndex}}));
    EXPECT_EQ(list(kOtherFolder), (Files{{kOtherFolder, kIndex}}));
}

TEST_F(PrintFilesTest, KeepsGreenPrintsUnlessFull) {
    struct statvfs fewBlocks = enough();
    fewBlocks.f_bavail--;
    fewBlocks.f_bfree = 6000;
    struct statvfs fewFiles = enough();
    fewFiles.f_favail--;
    fewFiles.f_ffree = 6000;
    addIndex(kGreenFolder, 1000);
    addIndex(kOtherFolder, 1001);
    for (const bool firstStart : {false, true}) {
        if (firstStart) emptyData();
        add(kGreenFolder, {{"print", kPrint}});
        space = enough();
        cleanUp(marker);
        EXPECT_EQ(list(kGreenFolder).count("print"), 1u);
        for (const auto& little : {fewBlocks, fewFiles}) {
            add(kGreenFolder, {{"print", kPrint}});
            space = little;
            cleanUp(marker);
            EXPECT_EQ(list(kGreenFolder).count("print"), 0u);
        }
    }
}

TEST_F(PrintFilesTest, KeepsGreenPrintsWithoutAClearAnswerAboutSpace) {
    const Files files = {{"print", kPrint}};
    add(kGreenFolder, files);
    emptyData();
    readFails = true;
    cleanUp(marker);
    readFails = false;
    for (const auto field : {&statvfs::f_blocks, &statvfs::f_files}) {
        space = full();
        space.*field = 0;
        cleanUp(marker);
    }
    space = full();
    space.f_frsize = 0;
    cleanUp(marker);
    EXPECT_EQ(list(kGreenFolder), files);
}

TEST_F(PrintFilesTest, KeepsGreenPrintsIfTheOthersMadeRoom) {
    const Files files = {{"print", kPrint}};
    add(kGreenFolder, files);
    add(kOtherFolder, files);
    emptyData();
    onRead = [this] { space = list(kOtherFolder).empty() ? enough() : full(); };
    cleanUp(marker);
    EXPECT_EQ(list(kGreenFolder), files);
    EXPECT_EQ(list(kOtherFolder), Files{});
}

TEST_F(PrintFilesTest, KeepsPrintsWithoutAClearAnswerAboutData) {
    const Files files = {{"print", kPrint}};
    add(kOtherFolder, files);
    ASSERT_TRUE(::android::base::WriteStringToFile("", data + "/file"));
    cleanUp(data + "/file/tzstorage");
    cleanUp(data + "/missing/tzstorage");  // /data not mounted
    EXPECT_EQ(list(kOtherFolder), files);
}

TEST_F(PrintFilesTest, KeepsTheIndexWhateverItsSize) {
    const std::string index = kOtherFolder;
    const Files files = {{index, kPrint}, {index + ".bak", kPrint}};
    add(kOtherFolder, files);
    emptyData();
    cleanUp(marker);
    EXPECT_EQ(list(kOtherFolder), files);
}

TEST_F(PrintFilesTest, KeepsOtherAppsFilesAndFollowsNoLink) {
    const Files files = {{"key", kPrint}, {"key.bak", kPrint}};
    add("keymaster", files);
    add(kGreenFolder, {});
    ASSERT_EQ(symlink((store + "/keymaster").c_str(), (store + "/" + kOtherFolder).c_str()), 0);
    ASSERT_EQ(symlink((store + "/keymaster/key").c_str(),
                      (store + "/" + kGreenFolder + "/link").c_str()), 0);
    emptyData();
    cleanUp(marker);
    EXPECT_EQ(list("keymaster"), files);
    EXPECT_EQ(list(kGreenFolder).size(), 1u);
}

TEST_F(PrintFilesTest, KeepsThePrintIfItsBackupStays) {
    add(kGreenFolder, {{"print", kPrint}});
    // A folder can't be unlinked.
    ASSERT_EQ(mkdir((store + "/" + kGreenFolder + "/print.bak").c_str(), 0700), 0);
    emptyData();
    cleanUp(marker);
    EXPECT_EQ(list(kGreenFolder).count("print"), 1u);
}

TEST_F(PrintFilesTest, NothingStoredYet) {
    emptyData();
    cleanUp(marker);
    EXPECT_EQ(access((store + "/" + kOtherFolder).c_str(), F_OK), -1);
}

}  // namespace
}  // namespace fpclean
