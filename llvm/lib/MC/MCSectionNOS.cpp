//===- lib/MC/MCSectionNOS.cpp - .NOS Machine Code Sections ---------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/MC/MCSectionNOS.h"
#include "llvm/ADT/StringSwitch.h"

using namespace llvm;

StringRef NOS::chunkKindName(uint64_t Kind) {
  switch (Kind) {
  case NOS_CHUNK_CODE:
    return "code";
  case NOS_CHUNK_CONSTANT:
    return "constant";
  case NOS_CHUNK_DATA:
    return "data";
  case NOS_CHUNK_ZERO:
    return "zero";
  case NOS_CHUNK_THREAD_DATA:
    return "thread_data";
  case NOS_CHUNK_THREAD_ZERO:
    return "thread_zero";
  case NOS_CHUNK_CONSTRUCTORS:
    return "constructors";
  case NOS_CHUNK_UNWIND:
    return "unwind";
  case NOS_CHUNK_ATTACHED:
    return "attached";
  default:
    return "unknown";
  }
}

uint64_t NOS::parseChunkKind(StringRef Name) {
  return StringSwitch<uint64_t>(Name)
      .Case("code", NOS_CHUNK_CODE)
      .Case("constant", NOS_CHUNK_CONSTANT)
      .Case("data", NOS_CHUNK_DATA)
      .Case("zero", NOS_CHUNK_ZERO)
      .Case("thread_data", NOS_CHUNK_THREAD_DATA)
      .Case("thread_zero", NOS_CHUNK_THREAD_ZERO)
      .Case("constructors", NOS_CHUNK_CONSTRUCTORS)
      .Case("unwind", NOS_CHUNK_UNWIND)
      .Case("attached", NOS_CHUNK_ATTACHED)
      .Default(0);
}
