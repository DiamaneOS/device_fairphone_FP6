// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

// rkpnames makes Android's remote key provisioning possible on a phone that is
// locked with DiamaneOS's key. KeyMint puts the device's names (brand, model
// and so on) into its certificate requests. It keeps them in storage of its
// own, and in a boot that is not green it uses a separate storage, which the
// factory left empty. So every request fails there. KeyMint has a command to
// store the names.
//
// It runs only when Settings asks (rkpnames.rc), once for each request, and
// ends by itself. "check" says whether requests work and cannot write. "store"
// sends the command once, after the checks in store(). The answer goes into a
// property, with the number of the request.
//
// It writes the five public names of rkp-names.conf, no serial number and no
// IMEI. KeyMint still reports the true boot state.

#define LOG_TAG "rkpnames"

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <sys/statvfs.h>
#include <sys/system_properties.h>
#include <unistd.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include <log/log.h>

#include "KeyMintApp.h"
#include "RkpNames.h"

namespace {

constexpr char kConfigPath[] = "/vendor/etc/diamaneos/rkp-names.conf";
constexpr char kMountsPath[] = "/proc/self/mountinfo";
constexpr size_t kMaxMountsBytes = 1024 * 1024;
constexpr char kBatteryPath[] = "/sys/class/power_supply/battery/capacity";
constexpr char kPersistPath[] = "/mnt/vendor/persist";
constexpr char kRecordDirectory[] = "/data/vendor/rkpnames";
constexpr char kLibrary[] = "/vendor/lib64/libminkdescriptor.so";
constexpr char kResultProperty[] = "vendor.diamaneos.rkpnames.result";

// nullopt if the file cannot be read or is longer than maxBytes.
std::optional<std::string> readFile(const char* path, size_t maxBytes) {
    const int fd = TEMP_FAILURE_RETRY(open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW));
    if (fd < 0) return std::nullopt;
    std::string text(maxBytes + 1, '\0');
    size_t size = 0;
    ssize_t n = 0;
    while (size < text.size() &&
           (n = TEMP_FAILURE_RETRY(read(fd, text.data() + size, text.size() - size))) > 0) {
        size += static_cast<size_t>(n);
    }
    close(fd);
    if (n < 0 || size > maxBytes) return std::nullopt;
    text.resize(size);
    return text;
}

// That KeyMint's storage lies on persist is part of the check of the mounts.
std::optional<uint64_t> freeKib() {
    struct statvfs persist;
    if (statvfs(kPersistPath, &persist) != 0) {
        ALOGE("Cannot read the free space on persist: %s", strerror(errno));
        return std::nullopt;
    }
    const auto free = rkpnames::usableKib(persist);
    ALOGI("persist: %s KiB and %llu files free",
          free ? std::to_string(*free).c_str() : "read-only, no",
          static_cast<unsigned long long>(persist.f_favail));
    return free;
}

rkpnames::GetEnvironment environment() {
    void* library = dlopen(kLibrary, RTLD_NOW);
    if (library == nullptr) return nullptr;
    return reinterpret_cast<rkpnames::GetEnvironment>(dlsym(library, "TZCom_getClientEnvObject"));
}

// init asks every service to stop with SIGTERM when a shutdown begins, and
// ends it by force later. The signal is held back, so that it cannot end the
// service in the middle of the write, and looked for before it. The write itself
// is KeyMint's, through qseecomd, which init stops last (shutdown critical).
bool stopping() {
    sigset_t pending;
    return sigpending(&pending) != 0 || sigismember(&pending, SIGTERM) != 0;
}

}  // namespace

int main(int argc, char** argv) {
    sigset_t term;
    sigemptyset(&term);
    sigaddset(&term, SIGTERM);
    if (sigprocmask(SIG_BLOCK, &term, nullptr) != 0) return 1;

    // init passes the request, its number, the boot state, the firmware release
    // and whether Android has started (rkpnames.rc).
    if (argc != 6) return 1;
    const std::string_view request = argv[1];
    const std::string number = argv[2];
    if ((request != "check" && request != "store") || !rkpnames::validNumber(number)) return 1;
    const auto text = readFile(kConfigPath, rkpnames::kMaxConfigBytes);
    const auto config = text ? rkpnames::parseConfig(*text) : std::nullopt;
    if (!config) {
        ALOGE("No valid configuration");
        return 1;
    }
    const rkpnames::Phone phone = {argv[3], argv[4], std::string_view(argv[5]) == "1",
                                   readFile(kMountsPath, kMaxMountsBytes).value_or("")};
    const rkpnames::Record record(kRecordDirectory);
    // Before the objects in the TEE go, so that a call that hangs there cannot
    // take the answer with it.
    const auto answer = [&](const rkpnames::Result& result) {
        ALOGI("%s: %s", argv[1], result.text.c_str());
        if (request == "store") record.keepResult(result.text);
        const std::string value = number + " " + rkpnames::word(result.outcome);
        __system_property_set(kResultProperty, value.c_str());
    };
    if (request == "check") {
        std::unique_ptr<rkpnames::KeyMintReadApp> keyMint;
        answer(rkpnames::check(phone, *config, record, [&keyMint]() -> rkpnames::KeyMintReader* {
            const auto get = environment();
            if (get != nullptr) keyMint = rkpnames::KeyMintReadApp::open(get);
            return keyMint.get();
        }, freeKib));
    } else {
        std::unique_ptr<rkpnames::KeyMintWriteApp> keyMint;
        answer(rkpnames::store(
                phone, *config, record,
                [&keyMint]() -> rkpnames::KeyMint* {
                    const auto get = environment();
                    if (get != nullptr) keyMint = rkpnames::KeyMintWriteApp::open(get);
                    return keyMint.get();
                },
                {[] { return rkpnames::parsePercent(readFile(kBatteryPath, 16).value_or("")); },
                 freeKib, stopping}));
    }
    return 0;
}
