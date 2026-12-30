// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "RkpNames.h"

// Qualcomm's calling convention for objects in the TEE. The type names matter:
// the vendor library's CFI checks the function type by name.
union ObjectArg;
typedef int32_t (*ObjectInvoke)(void* context, uint32_t operation, union ObjectArg* args,
                                uint32_t counts);
struct Object {
    ObjectInvoke invoke;
    void* context;
};
union ObjectArg {
    struct {
        void* ptr;
        size_t size;
    } b;
    struct Object o;
};

namespace rkpnames {

// The three commands of KeyMint the service knows.
enum class Command : uint32_t {
    kVersion = 0x200,
    kWriteNames = 0x220a,
    kCertificateRequest = 0x3125,
};

// getEnvironment returns the client environment object, as
// TZCom_getClientEnvObject in libminkdescriptor.so does.
typedef int32_t (*GetEnvironment)(struct Object* environment);

// KeyMint in the TEE, reached the way the vendor's KeyMint service does.
class Connection {
  public:
    // Fixed for the life of the connection. kRead refuses kWriteNames before
    // anything reaches the TEE.
    enum class Access { kRead, kWrite };
    static std::unique_ptr<Connection> open(GetEnvironment getEnvironment, Access access);
    ~Connection();

    // KeyMint's status, or nullopt if the command was not sent or not answered.
    std::optional<int32_t> send(Command command, const std::vector<uint8_t>& message);

  private:
    explicit Connection(Access access) : mAccess(access) {}

    const Access mAccess;
    struct Object mEnvironment = {};
    struct Object mOpener = {};
    struct Object mApp = {};
    struct Object mInterface = {};
    // The size the vendor's service uses for a request and its answer.
    alignas(4) uint8_t mBuffer[0xa000] = {};
};

// For check(): its connection is opened for reading.
class KeyMintReadApp final : public KeyMintReader {
  public:
    static std::unique_ptr<KeyMintReadApp> open(GetEnvironment getEnvironment);
    std::optional<int32_t> version() override;
    std::optional<int32_t> certificateRequest() override;

  private:
    explicit KeyMintReadApp(std::unique_ptr<Connection> connection)
        : mConnection(std::move(connection)) {}
    const std::unique_ptr<Connection> mConnection;
};

// For store().
class KeyMintWriteApp final : public KeyMint {
  public:
    static std::unique_ptr<KeyMintWriteApp> open(GetEnvironment getEnvironment);
    std::optional<int32_t> version() override;
    std::optional<int32_t> certificateRequest() override;
    std::optional<int32_t> writeNames(const Config& config) override;

  private:
    explicit KeyMintWriteApp(std::unique_ptr<Connection> connection)
        : mConnection(std::move(connection)) {}
    const std::unique_ptr<Connection> mConnection;
};

}  // namespace rkpnames
