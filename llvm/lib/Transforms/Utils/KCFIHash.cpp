//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/Transforms/Utils/KCFIHash.h"
#include "llvm/IR/Module.h"
#include "llvm/Support/BLAKE3.h"
#include "llvm/Support/Endian.h"
#include "llvm/TargetParser/Triple.h"

using namespace llvm;

bool llvm::hasForwardCFI(const Module &M) {
  return M.getTargetTriple().isOSNocturne() || M.getModuleFlag("kcfi");
}

uint64_t llvm::getKCFITypeID(StringRef TypeString) {
  BLAKE3Result<> Digest = BLAKE3::hash<>(ArrayRef<uint8_t>(
      reinterpret_cast<const uint8_t *>(TypeString.data()), TypeString.size()));
  uint64_t Id = support::endian::read64le(Digest.data());
  // 照合は -Id を足して 0 かを見るので、-Id == Id になる値は使わない。
  if (Id == 0 || Id == (uint64_t(1) << 63))
    Id ^= 1;
  return Id;
}
