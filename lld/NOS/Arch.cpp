//===- Arch.cpp -----------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Arch.h"
#include "llvm/BinaryFormat/COFF.h"
#include "llvm/Object/NOS.h"
#include <vector>

using namespace llvm;

namespace lld::nos {

namespace {
// x86-64：ページは 4 KiB、2 MiB、1 GiB（SDM 第 3 巻 5.5）。INT3 は 0xCC（SDM 第 2 巻の INT3）。PE32+ の Machine は
// IMAGE_FILE_MACHINE_AMD64（PE/COFF の仕様の Machine Types）。
constexpr uint64_t x86_64LargePages[] = {2ull << 20, 1ull << 30};

struct ArchFacts {
  StringRef name;
  uint64_t pageBytes;
  ArrayRef<uint64_t> largePageBytes;
  uint8_t codeFill;
  uint16_t peMachine;
};

// アーキテクチャーを足す時は、項を足す。保たれるレジスターの並びは、LLVM の Object の表（getNOSUnwindSavedNames）が持つ。
const ArchFacts facts[] = {
    {"x86-64", 4096, x86_64LargePages, 0xCC, COFF::IMAGE_FILE_MACHINE_AMD64},
};

std::vector<Arch> buildArchs() {
  std::vector<Arch> archs;
  for (const ArchFacts &f : facts)
    archs.push_back({f.name, f.pageBytes, f.largePageBytes, f.codeFill, f.peMachine,
                     object::getNOSUnwindSavedNames(f.name).size()});
  return archs;
}
} // namespace

const Arch *findArch(StringRef name) {
  static const std::vector<Arch> archs = buildArchs();
  for (const Arch &a : archs)
    if (a.name == name)
      return &a;
  return nullptr;
}

} // namespace lld::nos
