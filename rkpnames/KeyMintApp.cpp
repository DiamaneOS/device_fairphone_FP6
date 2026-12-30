// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

#include "KeyMintApp.h"

#include <cstring>

namespace rkpnames {

namespace {

// Numbers of input buffers, output buffers and output objects, 4 bits each.
constexpr uint32_t kInputToOutput = 0x11;
constexpr uint32_t kInputToObject = 0x1001;
constexpr uint32_t kRelease = 0xffff;

constexpr uint32_t kAppOpenerId = 151;
constexpr uint32_t kKeyMintInterfaceId = 150;
constexpr char kKeyMintName[] = "keymaster64";

bool openObject(const struct Object& from, const void* input, size_t size, struct Object* object) {
    union ObjectArg args[2] = {};
    args[0].b = {const_cast<void*>(input), size};
    if (from.invoke(from.context, 0, args, kInputToObject) != 0) return false;
    *object = args[1].o;
    return object->invoke != nullptr;
}

void release(const struct Object& object) {
    if (object.invoke != nullptr) object.invoke(object.context, kRelease, nullptr, 0);
}

}  // namespace

std::unique_ptr<Connection> Connection::open(GetEnvironment getEnvironment, Access access) {
    std::unique_ptr<Connection> app(new Connection(access));
    if (getEnvironment(&app->mEnvironment) != 0 || app->mEnvironment.invoke == nullptr ||
        !openObject(app->mEnvironment, &kAppOpenerId, sizeof(kAppOpenerId), &app->mOpener) ||
        !openObject(app->mOpener, kKeyMintName, sizeof(kKeyMintName) - 1, &app->mApp) ||
        !openObject(app->mApp, &kKeyMintInterfaceId, sizeof(kKeyMintInterfaceId),
                    &app->mInterface)) {
        return nullptr;
    }
    return app;
}

Connection::~Connection() {
    release(mInterface);
    release(mApp);
    release(mOpener);
    release(mEnvironment);
}

// The buffer holds the command word and the message, then the answer at the
// next word: the status word and the data.
std::optional<int32_t> Connection::send(Command command, const std::vector<uint8_t>& message) {
    if (command == Command::kWriteNames && mAccess != Access::kWrite) return std::nullopt;
    const uint32_t word = static_cast<uint32_t>(command);
    const size_t size = sizeof(word) + message.size();
    const size_t answer = (size + 3) & ~static_cast<size_t>(3);
    if (answer + 2 * sizeof(uint32_t) > sizeof(mBuffer)) return std::nullopt;
    memset(mBuffer, 0, sizeof(mBuffer));
    memcpy(mBuffer, &word, sizeof(word));
    if (!message.empty()) memcpy(mBuffer + sizeof(word), message.data(), message.size());
    // An answer that KeyMint does not write must not read as success.
    int32_t status = -1;
    memcpy(mBuffer + answer, &status, sizeof(status));
    union ObjectArg args[2] = {};
    args[0].b = {mBuffer, size};
    args[1].b = {mBuffer + answer, sizeof(mBuffer) - answer};
    if (mInterface.invoke(mInterface.context, 0, args, kInputToOutput) != 0) return std::nullopt;
    memcpy(&status, mBuffer + answer, sizeof(status));
    return status;
}

std::unique_ptr<KeyMintReadApp> KeyMintReadApp::open(GetEnvironment getEnvironment) {
    auto connection = Connection::open(getEnvironment, Connection::Access::kRead);
    if (!connection) return nullptr;
    return std::unique_ptr<KeyMintReadApp>(new KeyMintReadApp(std::move(connection)));
}

std::optional<int32_t> KeyMintReadApp::version() {
    return mConnection->send(Command::kVersion, {});
}

std::optional<int32_t> KeyMintReadApp::certificateRequest() {
    return mConnection->send(Command::kCertificateRequest, certificateRequestMessage());
}

std::unique_ptr<KeyMintWriteApp> KeyMintWriteApp::open(GetEnvironment getEnvironment) {
    auto connection = Connection::open(getEnvironment, Connection::Access::kWrite);
    if (!connection) return nullptr;
    return std::unique_ptr<KeyMintWriteApp>(new KeyMintWriteApp(std::move(connection)));
}

std::optional<int32_t> KeyMintWriteApp::version() {
    return mConnection->send(Command::kVersion, {});
}

std::optional<int32_t> KeyMintWriteApp::certificateRequest() {
    return mConnection->send(Command::kCertificateRequest, certificateRequestMessage());
}

std::optional<int32_t> KeyMintWriteApp::writeNames(const Config& config) {
    return mConnection->send(Command::kWriteNames, namesMessage(config));
}

}  // namespace rkpnames
