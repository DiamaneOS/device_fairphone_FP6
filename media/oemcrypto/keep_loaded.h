// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>

namespace fp6oemcrypto {

// OEMCrypto results. Every other value is some failure or warning.
constexpr int kSuccess = 0;
constexpr int kInitFailed = 1;

// The functions of the stock library this one stands in front of.
struct Stock {
    int (*initialize)() = nullptr;
    int (*terminate)() = nullptr;
    int (*getRandom)(uint8_t* data, size_t length) = nullptr;
    int (*openSession)(uint32_t* session) = nullptr;
    int (*createUsageTable)(uint8_t* header, size_t* length) = nullptr;
    int (*loadUsageTable)(const uint8_t* header, size_t length) = nullptr;
    // Keeps both libraries loaded when the service closes them, and undoes
    // that. A second hold changes nothing.
    bool (*hold)() = nullptr;
    void (*release)() = nullptr;

    bool complete() const {
        return initialize != nullptr && terminate != nullptr && getRandom != nullptr &&
               openSession != nullptr && createUsageTable != nullptr &&
               loadUsageTable != nullptr && hold != nullptr && release != nullptr;
    }
};

// Starts the Widevine trusted application once and keeps it (see
// oemcrypto.cpp).
class KeepLoaded {
  public:
    explicit KeepLoaded(const Stock& stock) : mStock(stock) {}

    int initialize();
    int terminate();
    int openSession(uint32_t* session);
    int createUsageTable(uint8_t* header, size_t* length);
    int loadUsageTable(const uint8_t* header, size_t length);

  private:
    bool answers();
    int end();

    const Stock mStock;
    std::mutex mLock;
    // The stock library is initialised.
    bool mUp = false;
    // The service has closed it, but it was kept.
    bool mKept = false;
    // The last call of its kind did not plainly succeed.
    bool mTableFailed = false;
    bool mSessionFailed = false;
};

}  // namespace fp6oemcrypto
