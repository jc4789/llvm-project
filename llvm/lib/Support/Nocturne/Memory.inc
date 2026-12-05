//===- Nocturne/Memory.inc - Nocturne Memory Implementation ----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Nocturne の私的な記憶は番地の予約（docs/nocturne-native-abi.md §7）で、頁は 0 で始まり、
// 触れられないか、読めるか、読み書きできる。実行できる頁は予約に無く、sandbox 内の
// コードの領域（CodeRegion：n_code_install / N_SANDBOX_CODE_REMOVE）だけが作る。
//
//===----------------------------------------------------------------------===//

#include "Nocturne.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/Support/Alignment.h"
#include "llvm/Support/Errc.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/Support/Process.h"
#include <utility>

namespace llvm {
namespace sys {

// Flags に対応する予約の access。予約の頁に実行の権利は無い。
static std::error_code accessFor(unsigned Flags, uint64_t &Access) {
  switch (Flags & Memory::MF_RWE_MASK) {
  case 0:
    Access = N_MEMORY_NONE;
    return std::error_code();
  case Memory::MF_READ:
    Access = N_MEMORY_READ;
    return std::error_code();
  case Memory::MF_WRITE:
  case Memory::MF_READ | Memory::MF_WRITE:
    Access = N_MEMORY_READ | N_MEMORY_WRITE;
    return std::error_code();
  default:
    return make_error_code(errc::permission_denied);
  }
}

MemoryBlock Memory::allocateMappedMemory(size_t NumBytes,
                                         const MemoryBlock *const NearBlock,
                                         unsigned PFlags, std::error_code &EC) {
  (void)NearBlock;
  EC = std::error_code();
  if (NumBytes == 0)
    return MemoryBlock();
  uint64_t Access = 0;
  EC = accessFor(PFlags, Access);
  if (EC)
    return MemoryBlock();

  static const size_t PageSize = Process::getPageSizeEstimate();
  size_t Bytes = alignTo(NumBytes, PageSize);
  void *Address = nullptr;
  n_result R = n_memory_reserve(0, Bytes, 0, 0, Access, 0, &Address);
  if (R < 0) {
    EC = nocturne::errorCode(R);
    return MemoryBlock();
  }
  // N_MEMORY_NONE の予約は番地だけなので、触れられない頁も commit しておき、
  // 後から protectMappedMemory で権利を付与できるようにする。
  if (Access == N_MEMORY_NONE) {
    if (n_result CR = n_memory_commit(0, Address, Bytes, N_MEMORY_NONE);
        CR < 0) {
      n_memory_release(0, Address, Bytes);
      EC = nocturne::errorCode(CR);
      return MemoryBlock();
    }
  }

  MemoryBlock Result;
  Result.Address = Address;
  Result.AllocatedSize = Bytes;
  Result.Flags = PFlags;
  return Result;
}

// 予約の全体だけを返す。予約の一部は N_ERR_INVALID。
std::error_code Memory::releaseMappedMemory(MemoryBlock &M) {
  if (M.Address == nullptr || M.AllocatedSize == 0)
    return std::error_code();

  n_result R = n_memory_release(0, M.Address, M.AllocatedSize);
  if (R < 0)
    return nocturne::errorCode(R);

  M.Address = nullptr;
  M.AllocatedSize = 0;
  return std::error_code();
}

std::error_code Memory::protectMappedMemory(const MemoryBlock &M,
                                            unsigned Flags) {
  if (M.Address == nullptr || M.AllocatedSize == 0)
    return std::error_code();
  if (!Flags)
    return make_error_code(errc::invalid_argument);
  uint64_t Access = 0;
  if (std::error_code EC = accessFor(Flags, Access))
    return EC;

  static const Align PageSize = Align(Process::getPageSizeEstimate());
  uintptr_t Start =
      alignAddr((const uint8_t *)M.Address - PageSize.value() + 1, PageSize);
  uintptr_t End =
      alignAddr((const uint8_t *)M.Address + M.AllocatedSize, PageSize);
  n_result R =
      n_memory_protect(0, reinterpret_cast<void *>(Start), End - Start, Access);
  if (R < 0)
    return nocturne::errorCode(R);
  return std::error_code();
}

// x86-64 の命令キャッシュは書き込みと一致しており、入れた頁はカーネルが新しく写した頁。
void Memory::InvalidateInstructionCache(const void *Addr, size_t Len) {
  (void)Addr;
  (void)Len;
}

// 区画の Flags に対応する N_CODE_*。0 は入れない区画。
static std::error_code codeKindFor(unsigned Flags, uint64_t &Kind) {
  switch (Flags & Memory::MF_RWE_MASK) {
  case 0:
    Kind = 0;
    return std::error_code();
  case Memory::MF_READ:
    Kind = N_CODE_CONSTANT;
    return std::error_code();
  case Memory::MF_WRITE:
  case Memory::MF_READ | Memory::MF_WRITE:
    Kind = N_CODE_DATA;
    return std::error_code();
  case Memory::MF_EXEC:
  case Memory::MF_READ | Memory::MF_EXEC:
    Kind = N_CODE_TEXT;
    return std::error_code();
  default:
    return make_error_code(errc::permission_denied);
  }
}

CodeRegion::CodeRegion(CodeRegion &&Other)
    : Base(std::exchange(Other.Base, nullptr)),
      Size(std::exchange(Other.Size, 0)) {}

CodeRegion &CodeRegion::operator=(CodeRegion &&Other) {
  if (this == &Other)
    return *this;
  if (Base) {
    struct n_range Range = {reinterpret_cast<uint64_t>(Base), Size};
    (void)n_handle_call(0, N_SANDBOX_CODE_REMOVE, &Range, sizeof Range);
    (void)n_memory_release(0, Base, Size);
  }
  Base = std::exchange(Other.Base, nullptr);
  Size = std::exchange(Other.Size, 0);
  return *this;
}

// 閉じると、入れた区画を外し、予約を返す。
CodeRegion::~CodeRegion() {
  if (Base) {
    struct n_range Range = {reinterpret_cast<uint64_t>(Base), Size};
    (void)n_handle_call(0, N_SANDBOX_CODE_REMOVE, &Range, sizeof Range);
    (void)n_memory_release(0, Base, Size);
  }
}

CodeRegion CodeRegion::reserve(size_t NumBytes, size_t Alignment,
                               std::error_code &EC) {
  EC = std::error_code();
  CodeRegion Region;
  static const size_t PageSize = Process::getPageSizeEstimate();
  size_t Bytes = alignTo(NumBytes, PageSize);
  void *Addr = nullptr;
  n_result R = n_memory_reserve(0, Bytes, Alignment, 0, N_MEMORY_NONE, 0, &Addr);
  if (R < 0) {
    EC = nocturne::errorCode(R);
    return Region;
  }
  Region.Base = static_cast<char *>(Addr);
  Region.Size = Bytes;
  return Region;
}

std::error_code CodeRegion::install(ArrayRef<Segment> Segments) {
  if (!Base)
    return make_error_code(errc::invalid_argument);
  SmallVector<struct n_code_segment, 4> Parts;
  for (const Segment &S : Segments) {
    uint64_t Kind = 0;
    if (std::error_code EC = codeKindFor(S.Flags, Kind))
      return EC;
    if (Kind && S.Size) {
      struct n_code_segment Seg = {};
      Seg.offset = S.Offset;
      Seg.bytes = S.Size;
      Seg.content = S.Content;
      Seg.content_bytes = S.ContentSize;
      Seg.kind = Kind;
      Parts.push_back(Seg);
    }
  }
  if (Parts.empty())
    return std::error_code();

  struct n_code_install What = {};
  What.bytes = sizeof What;
  What.address = reinterpret_cast<uint64_t>(Base);
  What.segments = Parts.data();
  What.segment_count = Parts.size();
  // space = 0 は今走っている sandbox の範囲に効く（§7）。
  n_result R = n_code_install(0, &What);
  if (R < 0)
    return nocturne::errorCode(R);
  return std::error_code();
}

std::error_code CodeRegion::remove(size_t Offset, size_t NumBytes) {
  // 空の範囲には入れが無い。カーネルは長さ 0 を誤りにする。
  if (!NumBytes)
    return std::error_code();
  if (!Base)
    return make_error_code(errc::invalid_argument);
  struct n_range Range = {reinterpret_cast<uint64_t>(Base) + Offset, NumBytes};
  n_result R = n_handle_call(0, N_SANDBOX_CODE_REMOVE, &Range, sizeof Range);
  if (R < 0)
    return nocturne::errorCode(R);
  return std::error_code();
}

} // namespace sys
} // namespace llvm
