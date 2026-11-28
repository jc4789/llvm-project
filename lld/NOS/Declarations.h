//===- Declarations.h -----------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 宣言のセクション（nos.h の「宣言」）から、スライスのテーブル REQUIRES、
// PROVIDES、DRIVER、RULES、KERNEL の中身を作る。
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_DECLARATIONS_H
#define LLD_NOS_DECLARATIONS_H

#include "Config.h"
#include "llvm/ADT/StringRef.h"
#include <optional>
#include <vector>

namespace lld::nos {

struct Provider {
  llvm::StringRef name;
  uint32_t major;
  uint32_t minor;
  uint32_t flags = 0; // nos.provides の NOS_PROVIDER_*。nos.requires は 0
};

struct DriverDeclaration {
  uint32_t flags;
  llvm::StringRef name;
};

// nos.kernel のレコード一つ：KERNEL のエントリーと、エラーで示す場所。
struct KernelDeclaration {
  nos_kernel entry;
  const Section *section;
  uint64_t offset;
};

struct Declarations {
  // nos.requires のレコード（宣言の順）。イメージの REQUIRES は、これと、
  // 使った入力のイメージのプロバイダーから Writer が作る。
  std::vector<Provider> required;
  // nos.provides のレコード。名前の byte の昇順（PROVIDES の番号の順）。
  std::vector<Provider> provided;
  std::optional<DriverDeclaration> driver;
  std::vector<uint8_t> rules;             // NOS_RULE_TERM_BYTES の項の並び
  std::vector<KernelDeclaration> kernels; // 段数の昇順

  // 名前のプロバイダーの PROVIDES の番号。無ければ -1。
  int provideIndex(llvm::StringRef name) const;
  // NOS_PROVIDER_PROCESS を提供する。
  bool providesProcess() const;
};

// 残った宣言のセクションを読む。出力の種類が持てない宣言はエラー。
Declarations collectDeclarations(const Ctx &ctx);

} // namespace lld::nos

#endif
