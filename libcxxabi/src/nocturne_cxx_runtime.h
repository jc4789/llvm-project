//===----------------------------------------------------------------------===//
//
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// libc++abi の Nocturne のランタイムの翻訳単位が共に使う物。

#ifndef NOCTURNE_CXX_RUNTIME_H
#define NOCTURNE_CXX_RUNTIME_H

#include "nocturne_cxx_abi.h"

namespace nocturne_cxx {

inline const n_cxx_type *type_at(const void *self, int64_t rel) noexcept {
  return reinterpret_cast<const n_cxx_type *>(static_cast<const uint8_t *>(self) + rel);
}

inline const n_cxx_type *pointee(const n_cxx_type *type) noexcept {
  return type_at(type, reinterpret_cast<const n_cxx_pointer_type *>(type)->pointee_rel);
}

inline const n_cxx_type *member_record(const n_cxx_type *type) noexcept {
  return type_at(type, reinterpret_cast<const n_cxx_member_ptr_type *>(type)->record_rel);
}

// 例外のオブジェクトの型 thrown から、捕まえる型 handler への変換（[except.handle]）。捕まえるなら true で、*adjusted を
// 捕まえる側に渡す値にする：ポインターの型ならポインターの値、ほかはオブジェクトの番地。*adjusted は初めに例外の
// オブジェクトの番地を持つ。
bool converts(const n_cxx_type *thrown, const n_cxx_type *handler, void **adjusted) noexcept;

// プロセスを失敗として打ち切る（N_PROCESS_ABORT）。from は原因の場所の番地。
[[noreturn]] void halt(const void *from) noexcept;

} // namespace nocturne_cxx

#endif // NOCTURNE_CXX_RUNTIME_H
