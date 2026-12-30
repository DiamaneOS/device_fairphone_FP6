// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

#include "Release.h"

#include <errno.h>

namespace teestorage {

bool release(const std::vector<std::string>& paths, const System& system, int maxTries) {
    if (system.freeze() != 0) return false;

    std::vector<std::string> left = paths;
    bool ok = true;
    for (int i = 0; i < maxTries; i++) {
        std::vector<std::string> busy;
        for (const auto& path : left) {
            const int error = system.unmount(path);
            if (error == EBUSY) {
                busy.push_back(path);
            } else if (error != 0 && error != EINVAL && error != ENOENT) {
                // EINVAL: no mount there. ENOENT: no such folder.
                ok = false;
            }
        }
        if (busy.empty()) return ok;
        left = busy;
        system.pause();
    }
    return false;
}

}  // namespace teestorage
