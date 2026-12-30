// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

#pragma once

#include <functional>
#include <string>
#include <vector>

namespace teestorage {

// The system calls, or a test's own. The first two return 0 or an errno value.
struct System {
    // From then on nothing can write to the filesystem any more.
    std::function<int()> freeze;
    std::function<int(const std::string& path)> unmount;
    std::function<void()> pause;
};

// Freezes the filesystem and then removes the mount on each path. One that is
// still in use is tried again after a pause, up to maxTries in all. If the
// filesystem can't be frozen, every mount stays. True if no mount is left.
bool release(const std::vector<std::string>& paths, const System& system, int maxTries);

}  // namespace teestorage
