// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

#pragma once

#include <sys/statvfs.h>

#include <functional>
#include <string>

namespace fpclean {

// The trusted app keeps its files in one of two folders on persist, named
// after the SHA-256 of its name. It uses the first in a start with the device
// maker's key (green) and the second otherwise.
constexpr char kGreenFolder[] = "RIY7A+mQm3EA4FsCUmkJo0b9dFUYP2YZ4P5hmMiZgeA_";
constexpr char kOtherFolder[] = "RIY7A+mQm3EA4FsCUmkJo0b9dFUYP2YZ4P5hmMiZgeA_Alt";

// statvfs, or a test's own.
using SpaceReader = std::function<int(const char* path, struct statvfs* space)>;

// Deletes prints that can't be in use from the two folders in store:
// - in the other folder in the first start with an empty /data, which has no
//   dataMarker yet.
// - in the green folder, where the device maker's system has its prints, only
//   if there is too little space for a new one. In that first start, or when
//   the other folder was used last.
void cleanUp(const std::string& dataMarker, const std::string& store,
             const SpaceReader& readSpace);

}  // namespace fpclean
