// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

// Seccomp filter and codec gate for the stock Qualcomm Codec2 video service
// (vendor.qti.media.c2@1.0-service).
//
// The tools renderer renames the service's libavservices_minijail.so
// dependency to this library (same name length, pinned input and output
// hashes). It comes before libavservices_minijail (which it links) and
// libcodec2_hidl@1.2 in the service's dependency order, so it defines the
// two functions the service's main() calls through them:
// - android::SetUpMinijail (before main() opens binder or loads the Qualcomm
//   store): installs DiamaneOS's filter (codec2-service.policy) for every
//   thread, then the stock policy on top through the real
//   libavservices_minijail.
// - the constructor of the Codec2 HIDL ComponentStore (with the Qualcomm
//   store, before main() registers the service): installs the filter if it
//   is not in place yet, checks the codec configuration (c2hwjail_check.cpp)
//   and builds the real HIDL store around a filtering store
//   (c2hwjail_store.cpp). That store offers the hardware encoders, the three
//   clear and the three secure hardware decoders as the user chose them, and
//   nothing if the check fails or the filter could not be installed. When the
//   user chose the clear ones for selected apps, the store checks each call's
//   binder caller UID (set by the kernel) and offers these decoders only to the
//   selected apps. The secure ones are for every app.
//   The stock HIDL library calls the store on the binder thread of the
//   incoming transaction (seen on the phone, 2026-11-15).
//
// - qc2::TargetSpec::getSupportedCodecs (when the Qualcomm codec plugin loads):
//   leaves only the allowed codecs in the set the plugin registers from.
//   libqcodec2_platform adds its built-in list for this SoC to what the target
//   specification names, so without this every decoder variant is registered
//   and probed. The first probe of the encoders-only state waits 4.9 s for a
//   decoder node it may not open (QC2V4L2DriverNode::openVideoDevice), which
//   holds back every client of the store, and system_server through the camera
//   service. The library has the DF_1_GLOBAL flag (Android.bp) so that this
//   definition also reaches the libraries the service loads with dlopen.
//
// The service always registers, so every Codec2 client (MediaCodec,
// MediaCodecList, system_server's checks at boot) gets an answer. Nothing
// here runs from an ELF constructor, nothing aborts on a failed check, and
// calls outside the policy fail with EPERM instead of killing the service.
// The Qualcomm library registers every codec when it cannot read its target
// specification. Clients see only the filtering store's list.

#define LOG_TAG "c2hwjail"

#include <dlfcn.h>
#include <unistd.h>

#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <unordered_set>

#include <C2Component.h>
#include <android-base/properties.h>
#include <hwbinder/IPCThreadState.h>
#include <log/log.h>

#include "c2hwjail.h"
#include "c2hwjail_store.h"

namespace {

constexpr char kPolicy[] = "/vendor/etc/seccomp_policy/codec2-service.policy";
#ifdef C2HWJAIL_LOG_ONLY
constexpr bool kLogOnly = true;
#else
constexpr bool kLogOnly = false;
#endif

constexpr char kMinijailLibrary[] = "libavservices_minijail.so";
constexpr char kSetUpMinijail[] =
        "_ZN7android13SetUpMinijailERKNSt3__112basic_stringIcNS0_11char_traitsIcEENS0_"
        "9allocatorIcEEEES8_";
constexpr char kHidlLibrary[] = "libcodec2_hidl@1.2.so";
constexpr char kPlatformLibrary[] = "libqcodec2_platform.so";
constexpr char kGetSupportedCodecs[] = "_ZN3qc210TargetSpec18getSupportedCodecsEv";
#define C2HWJAIL_STORE_CTOR \
    "_ZN7android8hardware5media2c24V1_25utils14ComponentStoreC1ERKNSt3__110shared_ptrI16C2ComponentStoreEE"

std::once_flag gFilterOnce;
bool gFilterInstalled = false;

void EnsureFilter() {
    std::call_once(gFilterOnce, [] {
        std::string detail;
        gFilterInstalled = c2hwjail::InstallFilter(kPolicy, kLogOnly, &detail);
        if (gFilterInstalled) {
            ALOGI("seccomp filter installed (%s, %s)", kLogOnly ? "log-only" : "EPERM",
                  detail.c_str());
        } else {
            ALOGE("seccomp filter not installed (%s): no hardware codec will be offered",
                  detail.c_str());
        }
    });
}

// Tells init whether the secure decoders are there (media/init.fp6.drm.rc).
void AnswerForWidevine() {
    const char* answer = c2hwjail::SecureDecodersAnswer(c2hwjail::DevicePlatform(), gFilterInstalled);
    if (answer != nullptr &&
        !android::base::SetProperty(c2hwjail::kSecureDecodersProperty, answer)) {
        ALOGE("cannot set %s to %s", c2hwjail::kSecureDecodersProperty, answer);
    }
}

// The real definition in a library the service already loaded.
void* RealSymbol(const char* library, const char* symbol) {
    void* handle = dlopen(library, RTLD_NOW | RTLD_NOLOAD);
    if (handle == nullptr) {
        ALOGE("%s is not loaded: %s", library, dlerror());
        return nullptr;
    }
    void* address = dlsym(handle, symbol);
    if (address == nullptr) {
        ALOGE("%s has no %s: %s", library, symbol, dlerror());
    }
    dlclose(handle);
    return address;
}

}  // namespace

namespace android {

// The stock service calls this before it opens binder or loads the store.
void SetUpMinijail(const std::string& base_policy_path, const std::string& additional_policy_path) {
    EnsureFilter();
    // Now: the stock policy allows no new connection, and setting a property
    // needs one.
    AnswerForWidevine();
    // The real one aborts when it cannot read the base policy. That would
    // stop the service from registering, so DiamaneOS's filter stays alone.
    if (access(base_policy_path.c_str(), R_OK) != 0) {
        ALOGE("stock seccomp policy %s unreadable, not stacked", base_policy_path.c_str());
        return;
    }
    using Fn = void (*)(const std::string&, const std::string&);
    auto real = reinterpret_cast<Fn>(RealSymbol(kMinijailLibrary, kSetUpMinijail));
    if (real == nullptr) {
        ALOGE("stock seccomp policy not stacked");
        return;
    }
    real(base_policy_path, additional_policy_path);
}

}  // namespace android

namespace qc2 {

// Only the name matters. The one object comes from libqcodec2_platform.
class TargetSpec {
  public:
    std::unordered_set<std::string> getSupportedCodecs();
};

std::unordered_set<std::string> TargetSpec::getSupportedCodecs() {
    std::unordered_set<std::string> codecs;
    // On AArch64 a member function takes `this` in x0 and the result's address
    // in x8, as this declaration does.
    using Fn = std::unordered_set<std::string> (*)(TargetSpec*);
    auto real = reinterpret_cast<Fn>(RealSymbol(kPlatformLibrary, kGetSupportedCodecs));
    if (real != nullptr) {
        codecs = real(this);
    }
    std::string reason;
    const std::set<std::string> allowed =
            c2hwjail::AllowedCodecs(c2hwjail::DevicePlatform(), &reason);
    const size_t known = codecs.size();
    c2hwjail::KeepAllowedCodecs(&codecs, allowed);
    ALOGI("codec plugin list (%s): %zu of %zu codecs kept", reason.c_str(), codecs.size(), known);
    return codecs;
}

}  // namespace qc2

// android::hardware::media::c2::V1_2::utils::ComponentStore::ComponentStore(
//     const std::shared_ptr<C2ComponentStore>&), complete-object constructor.
// On AArch64 it takes `this` in x0 and returns void, as declared here.
void c2hwjailStoreCtor(void* self, const std::shared_ptr<C2ComponentStore>& store)
        __asm__(C2HWJAIL_STORE_CTOR);
void c2hwjailStoreCtor(void* self, const std::shared_ptr<C2ComponentStore>& store) {
    EnsureFilter();
    std::set<std::string> allowed;
    std::set<std::string> callerChecked;
    std::string reason;
    if (!gFilterInstalled) {
        reason = "no seccomp filter";
    } else if (store == nullptr) {
        reason = "no Qualcomm store";
    } else {
        allowed = c2hwjail::AllowedCodecs(c2hwjail::DevicePlatform(), &reason, &callerChecked);
    }
    // The UID of the binder transaction this thread serves. Outside one it is
    // this service's own UID, which is never allowed.
    c2hwjail::CallerCheck check = c2hwjail::SelectedAppsCheck(c2hwjail::DevicePlatform(), [] {
        return static_cast<uid_t>(android::hardware::IPCThreadState::self()->getCallingUid());
    });
    std::shared_ptr<C2ComponentStore> filtered =
            c2hwjail::FilterStore(store, allowed, callerChecked, check);
    // Called outside a transaction: this counts what every caller gets.
    const size_t offered = filtered->listComponents().size();
    if (allowed.empty()) {
        ALOGE("codec configuration differs (%s): the store offers no hardware codec",
              reason.c_str());
    } else {
        ALOGI("codec configuration checked (%s): the store offers %zu components to every "
              "caller and %zu to selected apps only",
              reason.c_str(), offered, callerChecked.size());
    }
    using Ctor = void (*)(void*, const std::shared_ptr<C2ComponentStore>&);
    auto real = reinterpret_cast<Ctor>(RealSymbol(kHidlLibrary, C2HWJAIL_STORE_CTOR));
    // The service links libcodec2_hidl@1.2 for this very constructor, so the
    // lookup cannot fail on a booting system. Without it there is no store
    // to build at all.
    LOG_ALWAYS_FATAL_IF(real == nullptr, "cannot build the Codec2 store");
    real(self, filtered);
}
