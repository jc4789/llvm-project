//===- FileEntry.cpp - File references --------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
/// \file
/// Defines implementation for tsuki::FileEntry and tsuki::FileEntryRef.
//
//===----------------------------------------------------------------------===//

#include "tsuki/Basic/FileEntry.h"
#include "llvm/Support/VirtualFileSystem.h"

using namespace tsuki;

FileEntry::FileEntry() : UniqueID(0, 0) {}

FileEntry::~FileEntry() = default;

void FileEntry::closeFile() const { File.reset(); }
