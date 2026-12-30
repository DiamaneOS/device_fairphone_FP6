// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

#include "RkpNames.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <utility>

namespace rkpnames {

namespace {

constexpr size_t kMaxReleases = 32;
constexpr size_t kMaxRecordBytes = 4096;
constexpr size_t kMaxPathBytes = 255;

bool isDigit(char c) {
    return c >= '0' && c <= '9';
}

// N.N.N with 1 to 5 digits each.
bool validRelease(std::string_view text) {
    size_t digits = 0;
    size_t dots = 0;
    for (const char c : text) {
        if (isDigit(c)) {
            if (++digits > 5) return false;
        } else if (c == '.' && digits > 0) {
            digits = 0;
            if (++dots > 2) return false;
        } else {
            return false;
        }
    }
    return dots == 2 && digits > 0;
}

// An absolute path without a character that mountinfo would escape.
bool validPath(std::string_view text) {
    return text.size() > 1 && text.size() <= kMaxPathBytes && text.front() == '/' &&
           text.back() != '/' && std::all_of(text.begin(), text.end(), [](char c) {
               return c > ' ' && c <= '~' && c != '\\';
           });
}

// Printable ASCII without a space at either end.
bool validName(std::string_view text) {
    return !text.empty() && text.size() <= kMaxNameBytes && text.front() != ' ' &&
           text.back() != ' ' &&
           std::all_of(text.begin(), text.end(), [](char c) { return c >= ' ' && c <= '~'; });
}

// The first word of text, which it takes off together with the separator.
std::string_view nextWord(std::string_view& text, char separator) {
    const size_t end = text.find(separator);
    const std::string_view word = text.substr(0, end);
    text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
    return word;
}

class Fd {
  public:
    explicit Fd(int fd) : mFd(fd) {}
    ~Fd() {
        if (mFd >= 0) close(mFd);
    }
    Fd(const Fd&) = delete;
    Fd& operator=(const Fd&) = delete;
    int get() const { return mFd; }
    bool ok() const { return mFd >= 0; }

  private:
    int mFd;
};

bool writeAll(int fd, std::string_view text) {
    while (!text.empty()) {
        const ssize_t n = TEMP_FAILURE_RETRY(::write(fd, text.data(), text.size()));
        if (n <= 0) return false;
        text.remove_prefix(static_cast<size_t>(n));
    }
    return true;
}

bool lists(std::string_view releases, std::string_view release) {
    while (!releases.empty()) {
        const size_t end = releases.find('\n');
        if (releases.substr(0, end) == release) return true;
        if (end == std::string_view::npos) return false;
        releases.remove_prefix(end + 1);
    }
    return false;
}

// Tag::ATTESTATION_ID_* as KeyMint numbers them (byte string tags).
constexpr uint32_t kBytesTag = 9u << 28;
constexpr uint32_t kTagBrand = kBytesTag | 710;
constexpr uint32_t kTagDevice = kBytesTag | 711;
constexpr uint32_t kTagProduct = kBytesTag | 712;
constexpr uint32_t kTagManufacturer = kBytesTag | 716;
constexpr uint32_t kTagModel = kBytesTag | 717;

// A tag is a negative 32-bit integer in CBOR: 0x3a and -1 - n.
void appendName(std::vector<uint8_t>& message, uint32_t tag, const std::string& name) {
    const uint32_t n = ~tag;
    message.push_back(0x3a);
    for (const int shift : {24, 16, 8, 0}) message.push_back(static_cast<uint8_t>(n >> shift));
    message.push_back(static_cast<uint8_t>(0x40 | name.size()));
    message.insert(message.end(), name.begin(), name.end());
}

std::string describe(const std::optional<int32_t>& status) {
    return status ? "status " + std::to_string(*status) : "no answer";
}

}  // namespace

std::optional<Config> parseConfig(std::string_view text) {
    if (text.empty() || text.size() > kMaxConfigBytes || text.back() != '\n') return std::nullopt;
    Config config;
    const std::pair<std::string_view, std::string*> names[] = {
            {"brand", &config.brand},     {"device", &config.device},
            {"product", &config.product}, {"manufacturer", &config.manufacturer},
            {"model", &config.model},
    };
    while (!text.empty()) {
        const size_t end = text.find('\n');
        const std::string_view line = text.substr(0, end);
        text.remove_prefix(end + 1);
        if (line.substr(0, 1) == "#") continue;
        const size_t space = line.find(' ');
        if (space == std::string_view::npos) return std::nullopt;
        const std::string_view key = line.substr(0, space);
        const std::string_view value = line.substr(space + 1);
        if (key == "firmware") {
            if (!validRelease(value) || !config.firmware.emplace(value).second) return std::nullopt;
            continue;
        }
        if (key == "factory_storage") {
            if (!config.factoryStorage.empty() || !validPath(value)) return std::nullopt;
            config.factoryStorage = value;
            continue;
        }
        const auto name = std::find_if(std::begin(names), std::end(names),
                                       [&](const auto& entry) { return entry.first == key; });
        if (name == std::end(names) || !name->second->empty() || !validName(value)) {
            return std::nullopt;
        }
        *name->second = value;
    }
    if (config.factoryStorage.empty() || config.firmware.empty() ||
        config.firmware.size() > kMaxReleases ||
        std::any_of(std::begin(names), std::end(names),
                    [](const auto& entry) { return entry.second->empty(); })) {
        return std::nullopt;
    }
    return config;
}

bool isMountedReadOnly(std::string_view mounts, std::string_view folder) {
    struct Mount {
        std::string_view id, parent, device, root, point, options;
    };
    // The last mount the folder lies in, and the one on the folder itself.
    Mount below;
    std::optional<Mount> on;
    while (!mounts.empty()) {
        std::string_view line = nextWord(mounts, '\n');
        Mount mount;
        for (std::string_view* const field :
             {&mount.id, &mount.parent, &mount.device, &mount.root, &mount.point, &mount.options}) {
            *field = nextWord(line, ' ');
        }
        if (mount.point == folder) {
            // A second one can hide the first or lie beneath it.
            if (on) return false;
            on = mount;
        } else if (mount.point.size() > folder.size() &&
                   mount.point.substr(0, folder.size()) == folder &&
                   mount.point[folder.size()] == '/') {
            // A mount inside the folder can be writable.
            return false;
        } else if (mount.point.size() > 1 && folder.size() > mount.point.size() &&
                   folder.substr(0, mount.point.size()) == mount.point &&
                   folder[mount.point.size()] == '/') {
            below = mount;
        }
    }
    // The same folder of the same filesystem, and nothing mounted in between.
    if (!on || on->parent != below.id || on->device != below.device || below.root != "/" ||
        on->root != folder.substr(below.point.size())) {
        return false;
    }
    while (!on->options.empty()) {
        if (nextWord(on->options, ',') == "ro") return true;
    }
    return false;
}

std::vector<uint8_t> certificateRequestMessage() {
    // {4: h'' (challenge), 57: h'80' (an empty array of keys)}
    return {0xa2, 0x04, 0x40, 0x18, 0x39, 0x41, 0x80};
}

std::vector<uint8_t> namesMessage(const Config& config) {
    // {22: 5 (number of names), ...}
    std::vector<uint8_t> message = {0xa6, 0x16, 0x05};
    appendName(message, kTagBrand, config.brand);
    appendName(message, kTagDevice, config.device);
    appendName(message, kTagProduct, config.product);
    appendName(message, kTagManufacturer, config.manufacturer);
    appendName(message, kTagModel, config.model);
    return message;
}

// An empty string if there is no record yet, nullopt if it cannot be read.
std::optional<std::string> Record::read() const {
    const Fd fd(TEMP_FAILURE_RETRY(
            open((mDirectory + "/tried").c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW)));
    if (!fd.ok()) return errno == ENOENT ? std::optional<std::string>("") : std::nullopt;
    std::string text(kMaxRecordBytes + 1, '\0');
    size_t size = 0;
    while (size < text.size()) {
        const ssize_t n =
                TEMP_FAILURE_RETRY(::read(fd.get(), text.data() + size, text.size() - size));
        if (n < 0) return std::nullopt;
        if (n == 0) break;
        size += static_cast<size_t>(n);
    }
    text.resize(size);
    // A record that exists holds complete lines.
    if (size == 0 || size > kMaxRecordBytes || text.back() != '\n') return std::nullopt;
    return text;
}

bool Record::tried(const std::string& firmware) const {
    const auto releases = read();
    return !releases || lists(*releases, firmware);
}

// The old file or the complete new one, also after a sudden restart.
bool Record::replace(const char* name, const std::string& text) const {
    const std::string path = mDirectory + "/" + name;
    const std::string next = path + ".new";
    {
        const Fd fd(TEMP_FAILURE_RETRY(open(
                next.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600)));
        if (!fd.ok() || !writeAll(fd.get(), text) || fsync(fd.get()) != 0) {
            return false;
        }
    }
    const Fd directory(
            TEMP_FAILURE_RETRY(open(mDirectory.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC)));
    return directory.ok() && rename(next.c_str(), path.c_str()) == 0 && fsync(directory.get()) == 0;
}

bool Record::add(const std::string& firmware) const {
    const auto releases = read();
    if (!releases || !replace("tried", *releases + firmware + "\n")) return false;
    const auto stored = read();
    return stored && lists(*stored, firmware);
}

void Record::remove(const std::string& firmware) const {
    const auto releases = read();
    const std::string line = firmware + "\n";
    // add() put it at the end. An empty record would count as damaged.
    if (releases == line) {
        unlink((mDirectory + "/tried").c_str());
    } else if (releases && releases->ends_with(line)) {
        replace("tried", releases->substr(0, releases->size() - line.size()));
    }
}

void Record::keepResult(const std::string& result) const {
    replace("result", result + "\n");
}

bool validNumber(std::string_view text) {
    return !text.empty() && text.size() <= 9 && std::all_of(text.begin(), text.end(), isDigit);
}

std::optional<int> parsePercent(std::string_view text) {
    if (!text.empty() && text.back() == '\n') text.remove_suffix(1);
    if (text.empty() || text.size() > 3 || !std::all_of(text.begin(), text.end(), isDigit)) {
        return std::nullopt;
    }
    int value = 0;
    for (const char c : text) value = value * 10 + (c - '0');
    return value <= 100 ? std::optional<int>(value) : std::nullopt;
}

std::optional<uint64_t> usableKib(const struct statvfs& filesystem) {
    if ((filesystem.f_flag & ST_RDONLY) != 0) return std::nullopt;
    if (filesystem.f_favail < kMinFreeFiles) return 0;
    return uint64_t{filesystem.f_bavail} * filesystem.f_frsize / 1024;
}

const char* word(Outcome outcome) {
    switch (outcome) {
        case Outcome::kWorks:
            return "works";
        case Outcome::kWorksButNoRoom:
            return "works-full";
        case Outcome::kNeeded:
            return "needed";
        case Outcome::kNoRoom:
            return "full";
        case Outcome::kLowBattery:
            return "battery";
        case Outcome::kNo:
            return "no";
    }
    return "no";
}

namespace {

// The part both requests share. kNeeded only for the one status a write can
// change. keyMint is set once it was opened.
template <typename T>
Result ask(const Phone& phone, const Config& config, const std::function<T*()>& open, T** keyMint) {
    // The factory's names belong to a green boot. KeyMint's command would
    // replace them there.
    if (phone.bootState != "yellow" && phone.bootState != "orange") {
        return {Outcome::kNo, "Nothing to do in this boot state"};
    }
    if (config.firmware.count(phone.firmware) == 0) {
        return {Outcome::kNo, "Firmware not listed: " + phone.firmware};
    }
    // The boot state does not show which storage KeyMint uses: the bootloader
    // can leave out the switch to the separate one without an error. With the
    // factory's storage read-only, KeyMint cannot change it in such a boot.
    if (!isMountedReadOnly(phone.mounts, config.factoryStorage)) {
        return {Outcome::kNo, "Factory storage not read-only"};
    }
    *keyMint = open();
    if (*keyMint == nullptr) return {Outcome::kNo, "Cannot reach KeyMint"};
    const auto version = (*keyMint)->version();
    if (version != 0) return {Outcome::kNo, "KeyMint version: " + describe(version)};
    // The factory's storage has the names, so a request works there and nothing
    // is written either. KeyMint's choice of storage holds until the next boot.
    const auto status = (*keyMint)->certificateRequest();
    if (status == 0) return {Outcome::kWorks, "Certificate requests work"};
    if (status != kFieldEmpty) {
        return {Outcome::kNo, "Certificate request: " + describe(status)};
    }
    return {Outcome::kNeeded, "A field is empty"};
}

// The outcome if persist has no room for the names, nullopt if it has.
std::optional<Outcome> noRoom(const FreeSpace& freeKib) {
    const auto free = freeKib();
    if (!free) return Outcome::kNo;
    return *free < kMinFreeKib ? std::optional(Outcome::kNoRoom) : std::nullopt;
}

}  // namespace

Result check(const Phone& phone, const Config& config, const Record& record,
             const std::function<KeyMintReader*()>& open, const FreeSpace& freeKib) {
    KeyMintReader* keyMint = nullptr;
    const Result result = ask<KeyMintReader>(phone, config, open, &keyMint);
    if (result.outcome == Outcome::kNo) return result;
    if (result.outcome == Outcome::kNeeded && record.tried(phone.firmware)) {
        return {Outcome::kNo, "Already tried on firmware " + phone.firmware};
    }
    const auto full = noRoom(freeKib);
    if (!full) return result;
    return {result.outcome == Outcome::kWorks ? Outcome::kWorksButNoRoom : *full,
            result.text + ", but persist has no room"};
}

Result store(const Phone& phone, const Config& config, const Record& record,
             const std::function<KeyMint*()>& open, const Moment& moment) {
    // While an update can still be taken back, so can the record in /data. That
    // ends before Android counts as started.
    if (!phone.started) return {Outcome::kNo, "Android is still starting, names not written"};
    KeyMint* keyMint = nullptr;
    const Result result = ask<KeyMint>(phone, config, open, &keyMint);
    if (result.outcome != Outcome::kNeeded) return result;
    if (record.tried(phone.firmware)) {
        return {Outcome::kNo, "Already tried on firmware " + phone.firmware};
    }
    const auto battery = moment.battery();
    if (!battery) return {Outcome::kNo, "Battery level unknown, names not written"};
    if (*battery < kMinBattery) return {Outcome::kLowBattery, "Battery low, names not written"};
    // KeyMint would store some of the names and fail at the next one. Refused
    // here nothing was sent, so a later request may try again.
    if (const auto full = noRoom(moment.freeKib)) {
        return {*full, "Persist has no room, names not written"};
    }
    if (moment.stopping()) return {Outcome::kNo, "Shutting down, names not written"};
    if (!record.add(phone.firmware)) {
        return {Outcome::kNo, "Cannot record the write, names not written"};
    }
    // Recording waits for the storage, so look once more.
    if (moment.stopping()) {
        record.remove(phone.firmware);
        return {Outcome::kNo, "Shutting down, names not written"};
    }
    const auto start = std::chrono::steady_clock::now();
    const auto written = keyMint->writeNames(config);
    const auto time = std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(
                                             std::chrono::steady_clock::now() - start)
                                             .count()) +
                      " ms";
    const auto after = keyMint->certificateRequest();
    if (written != 0) {
        return {after == 0 ? Outcome::kWorks : Outcome::kNo,
                "Names not stored: " + describe(written) + " after " + time +
                        ", certificate request: " + describe(after)};
    }
    // Names were not the only empty field, or not the reason.
    if (after != 0) {
        return {Outcome::kNo, "Names stored in " + time + ", certificate requests still fail: " +
                                      describe(after)};
    }
    return {Outcome::kWorks, "Names stored in " + time + ", certificate requests work"};
}

}  // namespace rkpnames
