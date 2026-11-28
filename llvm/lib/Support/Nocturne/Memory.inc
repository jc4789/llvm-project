//===- Nocturne/Memory.inc - Nocturne Memory Implementation ----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Nocturne の私的な記憶は番地の予約（docs/nocturne-native-abi.md §7）で、頁は 0 で始まり、触れられないか、
// 読めるか、読み書きできる。実行できる頁は予約に無く、コードの領域（CodeRegion）への入れだけが作る。
// アプリは番地を選ばない。
//
//===----------------------------------------------------------------------===//

#include "Nocturne.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/Support/Alignment.h"
#include "llvm/Support/Errc.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/Support/Process.h"

namespace llvm {
namespace sys {

// Flags の頁の予約の access。予約の頁に実行の権利は無い。
static std::error_code accessFor(unsigned Flags, n_memory_access &Access) {
  switch (Flags & Memory::MF_RWE_MASK) {
  case 0:
    Access = N_MEMORY_ACCESS_NONE;
    return std::error_code();
  case Memory::MF_READ:
    Access = N_MEMORY_ACCESS_READ;
    return std::error_code();
  case Memory::MF_WRITE:
  case Memory::MF_READ | Memory::MF_WRITE:
    Access = N_MEMORY_ACCESS_READ_WRITE;
    return std::error_code();
  default:
    return make_error_code(errc::permission_denied);
  }
}

MemoryBlock Memory::allocateMappedMemory(size_t NumBytes,
                                         const MemoryBlock *const NearBlock,
                                         unsigned PFlags, std::error_code &EC) {
  EC = std::error_code();
  if (NumBytes == 0)
    return MemoryBlock();
  n_memory_access Access;
  EC = accessFor(PFlags, Access);
  if (EC)
    return MemoryBlock();

  static const size_t PageSize = Process::getPageSizeEstimate();
  size_t Bytes = alignTo(NumBytes, PageSize);
  n_result Address = n_memory_reserve(Bytes, 0, Access, 0);
  if (Address < 0) {
    EC = nocturne::errorCode(Address);
    return MemoryBlock();
  }
  // none の予約は番地だけなので、触れられない頁も frame を約束して commit する：protect が後で権利を与えられる。
  if (Access == N_MEMORY_ACCESS_NONE) {
    if (n_result R = n_memory_commit(Address, Bytes, N_MEMORY_ACCESS_NONE);
        R < 0) {
      n_memory_release(Address, Bytes);
      EC = nocturne::errorCode(R);
      return MemoryBlock();
    }
  }

  MemoryBlock Result;
  Result.Address = reinterpret_cast<void *>(Address);
  Result.AllocatedSize = Bytes;
  Result.Flags = PFlags;
  return Result;
}

// 予約の全体だけを返す。予約の一部は N_ERR_INVALID。
std::error_code Memory::releaseMappedMemory(MemoryBlock &M) {
  if (M.Address == nullptr || M.AllocatedSize == 0)
    return std::error_code();

  n_result R = n_memory_release(reinterpret_cast<size_t>(M.Address),
                                M.AllocatedSize);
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
  n_memory_access Access;
  if (std::error_code EC = accessFor(Flags, Access))
    return EC;

  static const Align PageSize = Align(Process::getPageSizeEstimate());
  uintptr_t Start =
      alignAddr((const uint8_t *)M.Address - PageSize.value() + 1, PageSize);
  uintptr_t End =
      alignAddr((const uint8_t *)M.Address + M.AllocatedSize, PageSize);
  n_result R = n_memory_protect(Start, End - Start, Access);
  if (R < 0)
    return nocturne::errorCode(R);
  return std::error_code();
}

// x86-64 の命令の cache は書き込みと一致している。入れた頁はカーネルが新しくコピーした頁。
void Memory::InvalidateInstructionCache(const void *Addr, size_t Len) {}

// 区画の Flags の入れの種類。0 は入れない区画。
static std::error_code codeKindFor(unsigned Flags, uint32_t &Kind) {
  switch (Flags & Memory::MF_RWE_MASK) {
  case 0:
    Kind = 0;
    return std::error_code();
  case Memory::MF_READ:
    Kind = N_CODE_KIND_CONSTANT;
    return std::error_code();
  case Memory::MF_WRITE:
  case Memory::MF_READ | Memory::MF_WRITE:
    Kind = N_CODE_KIND_DATA;
    return std::error_code();
  case Memory::MF_EXEC:
  case Memory::MF_READ | Memory::MF_EXEC:
    Kind = N_CODE_KIND_TEXT;
    return std::error_code();
  default:
    return make_error_code(errc::permission_denied);
  }
}

CodeRegion::CodeRegion(CodeRegion &&Other)
    : Handle(std::exchange(Other.Handle, -1)),
      Base(std::exchange(Other.Base, nullptr)),
      Size(std::exchange(Other.Size, 0)) {}

CodeRegion &CodeRegion::operator=(CodeRegion &&Other) {
  if (this == &Other)
    return *this;
  if (Handle >= 0)
    n_handle_close(n_handle{Handle});
  Handle = std::exchange(Other.Handle, -1);
  Base = std::exchange(Other.Base, nullptr);
  Size = std::exchange(Other.Size, 0);
  return *this;
}

// 閉じると、入れた全部が外れ、予約が返る。
CodeRegion::~CodeRegion() {
  if (Handle >= 0)
    n_handle_close(n_handle{Handle});
}

CodeRegion CodeRegion::reserve(size_t NumBytes, size_t Alignment,
                               std::error_code &EC) {
  EC = std::error_code();
  CodeRegion Region;
  static const size_t PageSize = Process::getPageSizeEstimate();
  size_t Bytes = alignTo(NumBytes, PageSize);
  n_result Base = n_memory_reserve(Bytes, Alignment, N_MEMORY_ACCESS_NONE, 0);
  if (Base < 0) {
    EC = nocturne::errorCode(Base);
    return Region;
  }
  n_code Code;
  if (n_result R = n_code_create(Base, Bytes, &Code); R < 0) {
    n_memory_release(Base, Bytes);
    EC = nocturne::errorCode(R);
    return Region;
  }
  Region.Handle = Code.handle;
  Region.Base = reinterpret_cast<char *>(Base);
  Region.Size = Bytes;
  return Region;
}

std::error_code CodeRegion::install(ArrayRef<Segment> Segments) {
  SmallVector<n_code_segment, 4> Parts;
  for (const Segment &S : Segments) {
    uint32_t Kind;
    if (std::error_code EC = codeKindFor(S.Flags, Kind))
      return EC;
    if (Kind && S.Size)
      Parts.push_back({S.Offset, S.Size, reinterpret_cast<size_t>(S.Content),
                       S.ContentSize, static_cast<n_code_kind>(Kind), 0});
  }
  if (Parts.empty())
    return std::error_code();
  // 表の無い入れ：どの表も bytes が 0。JIT のコードの巻き戻しの記録は、入れた後に実行の番地で __register_frame
  // が登録する（docs/nocturne-native-abi.md の「巻き戻しの表と例外」）。
  n_code_tables Tables{};
  Tables.bytes = sizeof Tables;
  n_result R = n_code_install(n_code{Handle}, Parts.data(), Parts.size(),
                              &Tables);
  if (R < 0)
    return nocturne::errorCode(R);
  return std::error_code();
}

std::error_code CodeRegion::remove(size_t Offset, size_t NumBytes) {
  // 空の範囲には入れが無い（install も空の区画を入れない）。カーネルは長さ 0 を誤りにする。
  if (!NumBytes)
    return std::error_code();
  n_result R = n_code_remove(n_code{Handle}, Offset, NumBytes);
  if (R < 0)
    return nocturne::errorCode(R);
  return std::error_code();
}

} // namespace sys
} // namespace llvm
