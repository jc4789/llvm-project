//===- Writer.h -----------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 出力のファイルを書く：.NOS のイメージ（Writer.cpp）、部分リンクのオブジェクト
// （Partial.cpp）、UEFI の PE32+（Uefi.cpp）。
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_WRITER_H
#define LLD_NOS_WRITER_H

#include "Layout.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/CachedHashString.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/StringRef.h"
#include <optional>
#include <string>

namespace lld::nos {

struct Declarations;

// NUL 終端の名前の並び。同じ名前は一つにする。
class StringTable {
public:
  uint32_t add(llvm::StringRef s);
  llvm::ArrayRef<uint8_t> data() const {
    return {reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size()};
  }

private:
  llvm::DenseMap<llvm::CachedHashStringRef, uint32_t> offsets;
  std::string bytes;
};

// エントリーポイントのアドレス。CODE のセクションに無ければエラー。
std::optional<uint64_t> entryAddress(const Ctx &ctx);

// リージョンの中身を書く。base[i] は regions[i] のファイルの中身の先頭。
// ベースリロケーションの場所（ベースからのアドレスの昇順）を返す。
std::vector<uint64_t> writeRegions(const Ctx &ctx, const ImageLayout &layout,
                                   llvm::ArrayRef<uint8_t *> base);

// bytes を path に書く。
void writeFile(llvm::StringRef path, llvm::ArrayRef<uint8_t> bytes,
               bool executable);

void writeImage(Ctx &ctx, const Declarations &decl, const ImageLayout &layout,
                uint64_t entry);
void writePartial(Ctx &ctx);
void writeUefi(Ctx &ctx, const ImageLayout &layout, uint64_t entry);

} // namespace lld::nos

#endif
