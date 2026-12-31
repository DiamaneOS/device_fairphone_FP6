// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

// liboemcrypto.so for the hardware-backed Widevine service: starts the
// Widevine trusted application once and keeps it.
//
// The service opens /vendor/lib64/liboemcrypto.so and looks up each OEMCrypto
// function by its number. The stock library is installed as liboemcry_fp.so
// (the tools renderer) and this one depends on it. dlsym on this library's
// handle also searches its dependencies, so every function but the five below
// is the stock one, called without a detour.
//
// Why: the trusted application writes to the secure storage at every start,
// and stock ends it whenever no app holds a session, so one app causes several
// starts. The writes go to a table that KeyMint's keys share. A write cut off
// at the wrong moment could damage it, so fewer writes are a smaller risk.
//
// - Terminate keeps the trusted application, unless the usage table failed to
//   load or to be created, the last session failed to open, or it no longer
//   answers. Then it ends, and the service unloads both libraries, as in stock.
// - Initialize after a kept one asks whether it still answers, and starts it
//   again if not.
// - The functions for sessions and the usage table pass through and note the
//   result.
// So it never starts more often than in stock. Everything ends with the
// process: the driver closes its connection to the trusted application.

#define LOG_TAG "liboemcrypto"

#include <android/log.h>
#include <dlfcn.h>

#include "keep_loaded.h"

extern "C" {
// OEMCrypto_GetRandom of the stock library. The reference also keeps that
// library a dependency.
int _oecc06(uint8_t* data, size_t length);
}

namespace {

using fp6oemcrypto::KeepLoaded;
using fp6oemcrypto::Stock;

constexpr char kThisLibrary[] = "liboemcrypto.so";
constexpr char kStockLibrary[] = "liboemcry_fp.so";

// This library's own reference to itself, and so to the stock one. KeepLoaded
// calls these two under its lock.
void* gSelf = nullptr;

bool Hold() {
    if (gSelf == nullptr) {
        gSelf = dlopen(kThisLibrary, RTLD_NOW | RTLD_NOLOAD);
        if (gSelf == nullptr) {
            __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, "Cannot stay loaded: %s", dlerror());
        }
    }
    return gSelf != nullptr;
}

// The service still has its own reference while it calls in here.
void Release() {
    __android_log_print(ANDROID_LOG_INFO, LOG_TAG, "The trusted app was ended");
    if (gSelf != nullptr) {
        dlclose(gSelf);
        gSelf = nullptr;
    }
}

Stock FindStock() {
    Stock stock;
    // Loaded already, as a dependency.
    void* library = dlopen(kStockLibrary, RTLD_NOW | RTLD_NOLOAD);
    if (library == nullptr) {
        __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, "%s is not loaded: %s", kStockLibrary,
                            dlerror());
        return stock;
    }
    stock.initialize = reinterpret_cast<int (*)()>(dlsym(library, "_oecc01"));
    stock.terminate = reinterpret_cast<int (*)()>(dlsym(library, "_oecc02"));
    stock.getRandom = _oecc06;
    stock.openSession = reinterpret_cast<int (*)(uint32_t*)>(dlsym(library, "_oecc09"));
    stock.createUsageTable =
            reinterpret_cast<int (*)(uint8_t*, size_t*)>(dlsym(library, "_oecc61"));
    stock.loadUsageTable =
            reinterpret_cast<int (*)(const uint8_t*, size_t)>(dlsym(library, "_oecc62"));
    stock.hold = Hold;
    stock.release = Release;
    // It stays: this library depends on it.
    dlclose(library);
    if (!stock.complete()) {
        __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, "%s lacks a function", kStockLibrary);
    }
    return stock;
}

KeepLoaded& Library() {
    static KeepLoaded* library = new KeepLoaded(FindStock());
    return *library;
}

}  // namespace

extern "C" {

// OEMCrypto_Initialize
__attribute__((visibility("default"))) int _oecc01() {
    return Library().initialize();
}

// OEMCrypto_Terminate
__attribute__((visibility("default"))) int _oecc02() {
    return Library().terminate();
}

// OEMCrypto_OpenSession
__attribute__((visibility("default"))) int _oecc09(uint32_t* session) {
    return Library().openSession(session);
}

// OEMCrypto_CreateUsageTableHeader
__attribute__((visibility("default"))) int _oecc61(uint8_t* header, size_t* length) {
    return Library().createUsageTable(header, length);
}

// OEMCrypto_LoadUsageTableHeader
__attribute__((visibility("default"))) int _oecc62(const uint8_t* header, size_t length) {
    return Library().loadUsageTable(header, length);
}

}  // extern "C"
