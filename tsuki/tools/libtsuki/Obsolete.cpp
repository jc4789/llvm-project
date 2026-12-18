//===- Obsolete.cpp - Obsolete libtsuki functions and types -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===--------------------------------------------------------------------===//
//
// This file contains libtsuki symbols whose underlying functionality has been
// removed from Tsuki, but which need to be kept around so as to retain ABI
// compatibility.
//
//===--------------------------------------------------------------------===//

#include "tsuki-c/CXString.h"
#include "tsuki-c/Index.h"
#include "tsuki-c/Platform.h"
#include "llvm/Support/raw_ostream.h"

extern "C" {

// The functions below used to be part of the C API for ARCMigrate, which has
// since been removed from Tsuki; they already used to print an error if Tsuki
// was compiled without arcmt support, so we continue doing so.
CXRemapping tsuki_getRemappings(const char *) {
  llvm::errs() << "error: ARCMigrate has been removed from Tsuki";
  return nullptr;
}

CXRemapping tsuki_getRemappingsFromFileList(const char **, unsigned) {
  llvm::errs() << "error: ARCMigrate has been removed from Tsuki";
  return nullptr;
}

unsigned tsuki_remap_getNumFiles(CXRemapping) {
  llvm::errs() << "error: ARCMigrate has been removed from Tsuki";
  return 0;
}

void tsuki_remap_getFilenames(CXRemapping, unsigned, CXString *, CXString *) {
  llvm::errs() << "error: ARCMigrate has been removed from Tsuki";
}

void tsuki_remap_dispose(CXRemapping) {
  llvm::errs() << "error: ARCMigrate has been removed from Tsuki";
}

} // extern "C"
