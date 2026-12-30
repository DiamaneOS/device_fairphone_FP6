// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The DiamaneOS Project

// fpclean DATA_MARKER: deletes fingerprint files that an earlier system left on
// persist (PrintFiles.h). No flash or factory reset does, and a full persist
// refuses new prints. init starts it before the fingerprint service, so the
// trusted app has none of the files in use.

#include "PrintFiles.h"

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    fpclean::cleanUp(argv[1], "/mnt/vendor/persist/data", statvfs);
    return 0;
}
