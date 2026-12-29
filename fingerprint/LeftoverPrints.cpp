// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

#define LOG_TAG "fp6-fingerprint"

#include "LeftoverPrints.h"

#include <fcntl.h>
#include <unistd.h>

#include <utility>

#include <android-base/logging.h>
#include <android-base/stringprintf.h>
#include <android-base/unique_fd.h>

namespace fp6 {

namespace {

constexpr int32_t kMainUser = 0;

// The main user and the ids Android gives to further users and profiles, lowest
// free one first. The module ignores a call for the user it already has, even
// with another path, so no two steps in a row may use the same id.
constexpr int32_t kUsers[] = {kMainUser, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19};

constexpr int kMaxAttempts = 3;

// Far more than the work takes. The session waits for it.
constexpr unsigned kTimeoutSec = 60;

// The marker is one digit, overwritten in place: the attempts so far, or
// kMaxAttempts once the work is done.
bool storeAttempts(int fd, int attempts) {
    const char digit = static_cast<char>('0' + attempts);
    return pwrite(fd, &digit, 1, 0) == 1 && fsync(fd) == 0;
}

}  // namespace

std::string printGroup(int32_t userId) {
    return ::android::base::StringPrintf("/data/vendor_de/%d/fpdata", userId);
}

bool LeftoverPrints::removeOnce(const std::string& marker) {
    if (std::exchange(mTried, true)) return true;
    ::android::base::unique_fd fd(
            open(marker.c_str(), O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600));
    char digit = '0';  // stays for a new, empty marker
    if (fd.get() < 0 || pread(fd.get(), &digit, 1, 0) < 0) {
        PLOG(ERROR) << "leftover prints: can't read the marker";
        return true;
    }
    const int attempts = digit - '0';
    if (attempts < 0 || attempts >= kMaxAttempts) return true;
    // Counted first, so that a crash or hang below counts too.
    if (!storeAttempts(fd.get(), attempts + 1)) {
        PLOG(ERROR) << "leftover prints: can't write the marker";
        return true;
    }
    {
        std::lock_guard lock(mMutex);
        mRunning = true;
    }
    bool selected = true;
    // A module call that never returns ends the process, which init restarts.
    alarm(kTimeoutSec);
    const bool done = removeAll(&selected);
    alarm(0);
    {
        std::lock_guard lock(mMutex);
        mRunning = false;
    }
    if (done && !storeAttempts(fd.get(), kMaxAttempts)) {
        PLOG(WARNING) << "leftover prints: can't write the marker";
    }
    return selected;
}

bool LeftoverPrints::removeAll(bool* selected) {
    // Everything listed under stock's spelling is kept.
    std::set<uint32_t> keep;
    std::set<uint32_t> mainUserIds;
    bool done = true;
    bool switched = true;
    for (int32_t userId : kUsers) {
        std::set<uint32_t> ids;
        if (!list(userId, printGroup(userId), &ids, &switched)) {
            // Nothing else was selected yet. The session reports the failure.
            if (userId == kMainUser) return false;
            done = false;
            break;
        }
        if (userId == kMainUser) mainUserIds = ids;
        keep.merge(ids);
    }
    int removed = 0;
    int failed = 0;
    if (done) {
        for (int32_t userId : kUsers) {
            std::set<uint32_t> ids;
            if (!list(userId, printGroup(userId) + "/", &ids, &switched)) {
                // The module would ignore the switch back to the same user.
                if (userId == kMainUser) switched = false;
                done = false;
                break;
            }
            for (uint32_t id : ids) {
                if (keep.contains(id)) continue;
                remove(userId, id) ? removed++ : failed++;
            }
        }
    }
    LOG(INFO) << "leftover prints: " << removed << " removed, " << failed << " failed"
              << (done ? "" : ", not all users checked");

    // After a failed switch the module may ignore the call for the main user.
    std::set<uint32_t> ids;
    *selected = switched && list(kMainUser, printGroup(kMainUser), &ids, &switched) &&
                ids == mainUserIds;
    return done && failed == 0;
}

bool LeftoverPrints::list(int32_t userId, const std::string& group, std::set<uint32_t>* ids,
                          bool* switched) {
    if (int err = mDevice->set_active_group(mDevice, userId, group.c_str()); err != 0) {
        LOG(ERROR) << "leftover prints: set_active_group(" << userId << "): " << err;
        *switched = false;
        return false;
    }
    {
        std::lock_guard lock(mMutex);
        mReported.clear();
    }
    // The module reports every print before enumerate() returns.
    if (int err = mDevice->enumerate(mDevice); err != 0) {
        LOG(ERROR) << "leftover prints: enumerate: " << err;
        return false;
    }
    std::lock_guard lock(mMutex);
    for (const auto& finger : mReported) {
        // The module returns 0 even if the trusted app did not switch.
        if (finger.gid != static_cast<uint32_t>(userId)) {
            LOG(ERROR) << "leftover prints: user " << userId << " not selected";
            return false;
        }
        ids->insert(finger.fid);
    }
    return true;
}

bool LeftoverPrints::remove(int32_t userId, uint32_t id) {
    {
        std::lock_guard lock(mMutex);
        mReported.clear();
    }
    // Success is the module's removal message. A print that could not be
    // deleted is missing from the next enumeration as well.
    const int err = mDevice->remove(mDevice, userId, id);
    std::lock_guard lock(mMutex);
    for (const auto& finger : mReported) {
        if (finger.fid == id) return true;
    }
    LOG(ERROR) << "leftover prints: remove: " << err;
    return false;
}

bool LeftoverPrints::onMessage(const fingerprint_msg_t* msg) {
    std::lock_guard lock(mMutex);
    if (!mRunning) return false;
    switch (msg->type) {
        case FINGERPRINT_TEMPLATE_ENUMERATING:
            // An empty group is reported as id 0.
            if (msg->data.enumerated.finger.fid != 0)
                mReported.push_back(msg->data.enumerated.finger);
            return true;
        case FINGERPRINT_TEMPLATE_REMOVED:
            mReported.push_back(msg->data.removed.finger);
            return true;
        case FINGERPRINT_ERROR:
            return true;  // of a failed removal, which has no removal message
        default:
            return false;
    }
}

}  // namespace fp6
