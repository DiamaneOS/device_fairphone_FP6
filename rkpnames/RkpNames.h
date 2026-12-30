// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

#pragma once

#include <sys/statvfs.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace rkpnames {

// The device's names for key attestation and the firmware releases on which
// KeyMint's handling of them was checked.
struct Config {
    std::set<std::string> firmware;  // "17.48.0"
    std::string brand;
    std::string device;
    std::string product;
    std::string manufacturer;
    std::string model;
    std::string factoryStorage;  // KeyMint's folder on persist from the factory
};

constexpr size_t kMaxConfigBytes = 4096;
// Longer CBOR strings have another header than the message that was checked.
constexpr size_t kMaxNameBytes = 23;

// Parses lines "<key> <value>\n", '#' starts a comment line. nullopt unless
// every line is valid, each key but firmware is there once and a release is
// listed.
std::optional<Config> parseConfig(std::string_view text);

// KeyMint's status for a certificate request with an empty field. Of the ten
// fields it checks, five are the names in the storage it uses in this boot. The
// others are the boot state, the lock state, the security level, the vbmeta
// digest and the OS version, which are filled on every phone where a request
// works once the names are there.
constexpr int32_t kFieldEmpty = -18;

// What a check may ask. Each command returns KeyMint's status, or nullopt if
// the call did not reach it.
class KeyMintReader {
  public:
    virtual ~KeyMintReader() = default;
    virtual std::optional<int32_t> version() = 0;
    // A certificate request for no keys with an empty challenge. The answer is
    // dropped, only the status counts.
    virtual std::optional<int32_t> certificateRequest() = 0;
};

// With the one command that writes. Only store() gets it.
class KeyMint : public KeyMintReader {
  public:
    virtual std::optional<int32_t> writeNames(const Config& config) = 0;
};

// The firmware releases on which a write was tried, one per line.
class Record {
  public:
    explicit Record(std::string directory) : mDirectory(std::move(directory)) {}
    // True as well if the record cannot be read, so that a write never repeats.
    bool tried(const std::string& firmware) const;
    // Adds the release and brings it to storage. False if it is not there
    // afterwards.
    bool add(const std::string& firmware) const;
    // Takes back what add() stored, for a write that was not sent.
    void remove(const std::string& firmware) const;
    // Keeps the last result next to the record, as the log is gone after a
    // restart. Nothing reads it but a person.
    void keepResult(const std::string& result) const;

  private:
    std::optional<std::string> read() const;
    bool replace(const char* name, const std::string& text) const;

    std::string mDirectory;
};

// True if folder is mounted over itself and read-only in mounts, the text of
// /proc/<pid>/mountinfo. The text shows it without access to persist.
bool isMountedReadOnly(std::string_view mounts, std::string_view folder);

// The number Settings gives a request: 1 to 9 digits.
bool validNumber(std::string_view text);
// "57\n" to 57, nullopt for anything but 0 to 100.
std::optional<int> parsePercent(std::string_view text);

// The messages after the command word.
std::vector<uint8_t> certificateRequestMessage();
std::vector<uint8_t> namesMessage(const Config& config);

// The answer to Settings, one word.
enum class Outcome {
    kWorks,           // "works": certificate requests work
    kWorksButNoRoom,  // "works-full": and persist has no room for further writes
    kNeeded,          // "needed": they fail because a field is empty, and a write may be tried
    kNoRoom,          // "full": the same, but persist has no room for the write
    kLowBattery,      // "battery"
    kNo,              // "no": anything else
};
const char* word(Outcome outcome);

struct Result {
    Outcome outcome;
    std::string text;  // the line to log
};

// The state of the phone. mounts is the text of the service's mountinfo.
struct Phone {
    std::string bootState;
    std::string firmware;
    bool started;  // sys.boot_completed
    std::string mounts;
};

// The free space on persist in KiB, nullopt if unknown or if nobody can write
// there.
using FreeSpace = std::function<std::optional<uint64_t>()>;
// The names take 128 KiB with their backups. The rest is for others, whose
// writes must not fail because of this one: the fingerprint sensor's trusted
// app needs up to 4.1 MiB, Widevine's 40 KiB.
constexpr uint64_t kMinFreeKib = 5 * 1024;
// The names are 22 files, and a filesystem can run out of these first.
constexpr uint64_t kMinFreeFiles = 128;

// What a process that is not root may still use: 0 if there are too few files
// left, nullopt if the filesystem is read-only, as the kernel can make it after
// an error.
std::optional<uint64_t> usableKib(const struct statvfs& filesystem);

// Whether certificate requests work. Writes nothing: neither to KeyMint, which
// it cannot, nor to the record. Both open KeyMint only once it is needed. open
// returns nullptr if it cannot be reached, and keeps the object, so that the
// caller can answer before it goes.
Result check(const Phone& phone, const Config& config, const Record& record,
             const std::function<KeyMintReader*()>& open, const FreeSpace& freeKib);

// What can change until right before the write.
struct Moment {
    std::function<std::optional<int>()> battery;  // percent, nullopt if unknown
    FreeSpace freeKib;
    std::function<bool()> stopping;  // init has asked the service to stop
};
constexpr int kMinBattery = 30;

// Checks everything again and writes the names if every condition holds.
Result store(const Phone& phone, const Config& config, const Record& record,
             const std::function<KeyMint*()>& open, const Moment& moment);

}  // namespace rkpnames
