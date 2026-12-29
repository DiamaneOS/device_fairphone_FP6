// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

#pragma once

#include <cstdint>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "LegacyHal.h"

namespace fp6 {

// The path that selects a user's prints, in stock's spelling. The trusted app
// uses it as a name only: the prints are in its own storage on persist, which
// no flash or factory reset clears.
std::string printGroup(int32_t userId);

// Removes the prints an earlier OS stored under the same path with a slash at
// the end, the default of LineageOS's common service, which /e/OS uses. They
// are never listed under stock's spelling, so nothing else removes them and
// they take up space on persist.
class LeftoverPrints {
  public:
    explicit LeftoverPrints(fingerprint_device_t* device) : mDevice(device) {}

    // Does the work once per install, for all users. The marker file counts the
    // attempts, one per process, so a failing or crashing module is left alone
    // after a few.
    // The caller holds moduleMutex() and passes module messages to onMessage().
    // Returns false if the main user's prints are not selected afterwards. The
    // process has to restart then, as the module can't be told to try again.
    bool removeOnce(const std::string& marker);

    // Returns true if the message belongs to removeOnce().
    bool onMessage(const fingerprint_msg_t* msg);

  private:
    bool removeAll(bool* selected);
    bool list(int32_t userId, const std::string& group, std::set<uint32_t>* ids, bool* switched);
    bool remove(int32_t userId, uint32_t id);

    fingerprint_device_t* const mDevice;
    bool mTried = false;
    std::mutex mMutex;  // guards the members below, never held in a module call
    bool mRunning = false;
    std::vector<fingerprint_finger_id_t> mReported;  // by the current module call
};

}  // namespace fp6
