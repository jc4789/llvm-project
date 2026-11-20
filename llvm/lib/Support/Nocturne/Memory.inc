//===- Nocturne/Memory.inc - Nocturne Memory Implementation ----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Nocturne's memory pages are zero-filled and readable, and either writable or
// executable, never both. An app does not choose where they go.
//
//===----------------------------------------------------------------------===//

#include "Nocturne.h"
#include "llvm/Support/Alignment.h"
#include "llvm/Support/Errc.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/Support/Process.h"

namespace llvm {
namespace sys {

// The access Nocturne gives for Flags, or 0 for none it gives.
static int accessFor(unsigned Flags) {
  switch (Flags & Memory::MF_RWE_MASK) {
  case Memory::MF_READ:
    return N_MEMORY_READ;
  case Memory::MF_WRITE:
  case Memory::MF_READ | Memory::MF_WRITE:
    return N_MEMORY_READ_WRITE;
  case Memory::MF_EXEC:
  case Memory::MF_READ | Memory::MF_EXEC:
    return N_MEMORY_READ_EXECUTE;
  default:
    return 0;
  }
}

MemoryBlock Memory::allocateMappedMemory(size_t NumBytes,
                                         const MemoryBlock *const NearBlock,
                                         unsigned PFlags, std::error_code &EC) {
  EC = std::error_code();
  if (NumBytes == 0)
    return MemoryBlock();
  int Access = accessFor(PFlags);
  if (!Access) {
    EC = make_error_code(errc::permission_denied);
    return MemoryBlock();
  }

  static const size_t PageSize = Process::getPageSizeEstimate();
  size_t Bytes = alignTo(NumBytes, PageSize);
  void *Address = nullptr;
  n_result R = n_memory_reserve(Bytes, Access, &Address);
  if (R < 0) {
    EC = nocturne::errorCode(R);
    return MemoryBlock();
  }

  MemoryBlock Result;
  Result.Address = Address;
  Result.AllocatedSize = Bytes;
  Result.Flags = PFlags;
  return Result;
}

std::error_code Memory::releaseMappedMemory(MemoryBlock &M) {
  if (M.Address == nullptr || M.AllocatedSize == 0)
    return std::error_code();

  n_result R = n_memory_release(M.Address, M.AllocatedSize);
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
  int Access = accessFor(Flags);
  if (!Access)
    return make_error_code(errc::permission_denied);

  static const Align PageSize = Align(Process::getPageSizeEstimate());
  uintptr_t Start =
      alignAddr((const uint8_t *)M.Address - PageSize.value() + 1, PageSize);
  uintptr_t End =
      alignAddr((const uint8_t *)M.Address + M.AllocatedSize, PageSize);
  n_result R = n_memory_protect(reinterpret_cast<void *>(Start), End - Start,
                                Access);
  if (R < 0)
    return nocturne::errorCode(R);
  return std::error_code();
}

// x86-64 keeps instruction caches coherent with the writes.
void Memory::InvalidateInstructionCache(const void *Addr, size_t Len) {}

} // namespace sys
} // namespace llvm
