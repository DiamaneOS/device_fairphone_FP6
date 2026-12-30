// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

// tee_storage_release: a clean end for persist at a shutdown.
//
// The factory's KeyMint and Widevine folders on persist are mounted read-only
// (boot/init.qcom.rc). While something is mounted inside persist it can't be
// unmounted, and init leaves out everything that is mounted read-only. The next
// start would then have to replay the filesystem's journal.
//
// The factory's folders must not be writable for a moment, whatever still runs.
// So persist is frozen before the mounts go: it can be read, a write waits
// forever, and ext4 has written out its journal and marked itself clean.
//
// All of it waits for init's SIGTERM, which comes after the services that use
// the trusted apps have ended.

#include <errno.h>
#include <fcntl.h>
#include <linux/fs.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <unistd.h>

#include "Release.h"

namespace {

constexpr char kPersist[] = "/mnt/vendor/persist";
// TrustZone names an app's folder after the SHA-256 of the app's name, in base64 with '_' for '='.
// These are "qti.keymaster64" and "qti.widevine", the same on every phone.
constexpr char kKeyMint[] =
        "/mnt/vendor/persist/data/TJq45N+u6MraYnDpdwX1NxrT78vPZnNjedz4cUqkEMs_";
constexpr char kWidevine[] =
        "/mnt/vendor/persist/data/YZm5lRjzHwRvSJmYWk6JKdcseU9MOZKtKMwDuTxz5vo_";

// init tries to unmount every 100 ms, for the rest of its 6 s.
constexpr useconds_t kPauseUs = 5 * 1000;
constexpr int kMaxTries = 1000;

// If persist isn't mounted this is a folder of a tmpfs, which can't be frozen.
int freezePersist() {
    const int fd = open(kPersist, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) return errno;
    const int error = ioctl(fd, FIFREEZE, 0) == 0 ? 0 : errno;
    close(fd);
    return error;
}

}  // namespace

int main() {
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGTERM);
    int signal = 0;
    if (sigprocmask(SIG_BLOCK, &signals, nullptr) != 0 || sigwait(&signals, &signal) != 0) return 1;

    const teestorage::System system{
            .freeze = freezePersist,
            .unmount =
                    [](const std::string& path) {
                        return umount2(path.c_str(), UMOUNT_NOFOLLOW) == 0 ? 0 : errno;
                    },
            .pause = [] { usleep(kPauseUs); },
    };
    return teestorage::release({kKeyMint, kWidevine}, system, kMaxTries) ? 0 : 1;
}
