// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

#include "keep_loaded.h"

namespace fp6oemcrypto {

bool KeepLoaded::answers() {
    uint8_t random[16];
    return mStock.getRandom(random, sizeof(random)) == kSuccess;
}

// As stock: the trusted application ends, and the libraries go with it once
// the service closes them.
int KeepLoaded::end() {
    mUp = false;
    mKept = false;
    mTableFailed = false;
    mSessionFailed = false;
    const int result = mStock.terminate();
    mStock.release();
    return result;
}

int KeepLoaded::initialize() {
    std::lock_guard<std::mutex> lock(mLock);
    if (!mStock.complete()) {
        return kInitFailed;
    }
    if (mUp && mKept) {
        // The trusted application may have stopped while nobody used it. It
        // has to answer, or it is started again as the service expects.
        if (answers()) {
            mKept = false;
            return kSuccess;
        }
        end();
    }
    const int result = mStock.initialize();
    if (result == kSuccess) {
        mUp = true;
    }
    return result;
}

int KeepLoaded::terminate() {
    std::lock_guard<std::mutex> lock(mLock);
    if (!mStock.complete()) {
        return kSuccess;
    }
    // Kept only while all is well. After an error the service expects a fresh
    // start from closing it. The trusted application also refuses to create a
    // usage table while it holds one that failed to load.
    if (mUp && !mTableFailed && !mSessionFailed && answers() && mStock.hold()) {
        mKept = true;
        return kSuccess;
    }
    return end();
}

int KeepLoaded::openSession(uint32_t* session) {
    std::lock_guard<std::mutex> lock(mLock);
    if (!mStock.complete()) {
        return kInitFailed;
    }
    const int result = mStock.openSession(session);
    mSessionFailed = result != kSuccess;
    return result;
}

int KeepLoaded::createUsageTable(uint8_t* header, size_t* length) {
    std::lock_guard<std::mutex> lock(mLock);
    if (!mStock.complete()) {
        return kInitFailed;
    }
    // The service asks for the size first. That fails too, and the real call
    // after it clears the mark.
    const int result = mStock.createUsageTable(header, length);
    mTableFailed = result != kSuccess;
    return result;
}

int KeepLoaded::loadUsageTable(const uint8_t* header, size_t length) {
    std::lock_guard<std::mutex> lock(mLock);
    if (!mStock.complete()) {
        return kInitFailed;
    }
    const int result = mStock.loadUsageTable(header, length);
    mTableFailed = result != kSuccess;
    return result;
}

}  // namespace fp6oemcrypto
