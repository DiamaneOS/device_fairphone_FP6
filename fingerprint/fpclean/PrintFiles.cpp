// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

#define LOG_TAG "fpclean"

#include "PrintFiles.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <memory>
#include <utility>
#include <vector>

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/unique_fd.h>

namespace fpclean {

namespace {

// Prints, unfinished ones too, have 128 KiB or more. The index, the tokens and
// the sensor's own records have 8 KiB or less and stay. The storage layer drops
// a print from the index when it finds no file for it.
constexpr off_t kMinPrintSize = 100 * 1024;

constexpr char kBackup[] = ".bak";

// A new print takes up to 4.1 MiB with what it grows by in use.
constexpr uint64_t kMinFreeSpace = 5 * 1024 * 1024;
constexpr uint64_t kMinFreeFiles = 128;

// Without /data the marker is missing as well, but so is its folder.
bool isFirstStart(const std::string& dataMarker) {
    struct stat st;
    return stat(::android::base::Dirname(dataMarker).c_str(), &st) == 0 &&
           lstat(dataMarker.c_str(), &st) != 0 && errno == ENOENT;
}

// The trusted app writes a folder's index, which has the folder's name, with
// every print it stores or deletes there.
bool otherFolderUsedLast(const std::string& store) {
    struct stat green, other;
    if (lstat((store + "/" + kGreenFolder + "/" + kGreenFolder).c_str(), &green) != 0 ||
        lstat((store + "/" + kOtherFolder + "/" + kOtherFolder).c_str(), &other) != 0) {
        return false;
    }
    return other.st_mtime > green.st_mtime;
}

// What qseecomd can still use, without the blocks kept for root.
bool isFull(const std::string& store, const SpaceReader& readSpace) {
    struct statvfs space = {};
    if (readSpace(store.c_str(), &space) != 0) {
        PLOG(ERROR) << "can't read the free space";
        return false;
    }
    // No answer.
    if (space.f_blocks == 0 || space.f_frsize == 0 || space.f_files == 0) return false;
    return uint64_t{space.f_bavail} * space.f_frsize < kMinFreeSpace ||
           space.f_favail < kMinFreeFiles;
}

bool removeFile(int folder, const std::string& name) {
    if (unlinkat(folder, name.c_str(), 0) == 0 || errno == ENOENT) return true;
    PLOG(ERROR) << "can't delete a print file";
    return false;
}

void removePrints(const std::string& store, const std::string& name) {
    ::android::base::unique_fd fd(
            open((store + "/" + name).c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
    if (fd.get() < 0) {
        if (errno != ENOENT) PLOG(ERROR) << "can't open a folder";
        return;
    }
    std::unique_ptr<DIR, decltype(&closedir)> dir(::android::base::Fdopendir(std::move(fd)),
                                                  closedir);
    if (dir == nullptr) {
        PLOG(ERROR) << "can't list a folder";
        return;
    }
    const int folder = dirfd(dir.get());
    std::vector<std::string> prints;
    while (const dirent* entry = readdir(dir.get())) {
        struct stat st;
        if (fstatat(folder, entry->d_name, &st, AT_SYMLINK_NOFOLLOW) == 0 &&
            S_ISREG(st.st_mode) && st.st_size >= kMinPrintSize) {
            prints.emplace_back(entry->d_name);
        }
    }
    int removed = 0;
    for (const std::string& print : prints) {
        // The storage layer would restore a file from its backup, and a small
        // one is not recognised by itself. So the other of the two goes first.
        const std::string other = print.ends_with(kBackup)
                                          ? print.substr(0, print.size() - strlen(kBackup))
                                          : print + kBackup;
        if (print == name || other == name) continue;  // the index
        if (removeFile(folder, other) && removeFile(folder, print)) removed++;
    }
    if (prints.empty()) return;
    // On persist before init creates the marker on /data.
    if (fsync(folder) != 0) PLOG(ERROR) << "can't sync a folder";
    LOG(INFO) << name.substr(name.rfind('_')) << ": " << removed << " of " << prints.size()
              << " print files deleted";
}

}  // namespace

void cleanUp(const std::string& dataMarker, const std::string& store,
             const SpaceReader& readSpace) {
    const bool firstStart = isFirstStart(dataMarker);
    if (firstStart) removePrints(store, kOtherFolder);
    // Read after that, which may have made enough room.
    if ((firstStart || otherFolderUsedLast(store)) && isFull(store, readSpace)) {
        removePrints(store, kGreenFolder);
    }
}

}  // namespace fpclean
