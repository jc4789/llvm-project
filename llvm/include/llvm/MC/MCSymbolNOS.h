//===- llvm/MC/MCSymbolNOS.h - .NOS Machine Code Symbols --------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOBJ の名前と、名前に付けた印（docs/nos.md の 5.2、5.3）。範囲は、イメージの
// 中で見える物（IMAGE）と、そうでない物（LOCAL）。定義の有無と、定義の塊から決まる
// 旗（DEFINED、関数、スレッドごと）は書き手が決める。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_MC_MCSYMBOLNOS_H
#define LLVM_MC_MCSYMBOLNOS_H

#include "common/nos.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/MC/MCSymbol.h"
#include "llvm/MC/MCSymbolTableEntry.h"
#include <cstdint>

namespace llvm {

/// MCContext の BumpPtrAllocator に置くので、自明に壊せる形に保つ。文字列の印は
/// MCContext::allocateString で写した物を指す。
class MCSymbolNOS : public MCSymbol {
  mutable uint64_t Marks = 0; // NOS_SYM_EXPORT・GATE・IMPORT・REPEATABLE・FUNCTION・THREAD
  mutable uint64_t ImportFlags = 0; // NOS_IMPORT_OPTIONAL
  mutable bool External = false; // 範囲が IMAGE
  mutable bool Keep = false;
  mutable StringRef Library;  // インポートの元か、転送の先
  mutable StringRef Shape;    // 呼び出しの形の印の語（3.5）
  mutable StringRef Assumes;  // 前提の機能の並び（5.3）
  mutable uint64_t Table = 0; // 定義の塊を足すイメージの表（5.3）
  mutable StringRef WrittenName; // 名前の表に書く名前。空なら MC の名前

public:
  MCSymbolNOS(const MCSymbolTableEntry *Name, bool IsTemporary)
      : MCSymbol(Name, IsTemporary) {}

  void setExternal(bool Value) const { External = Value; }
  bool isExternal() const { return External; }

  uint64_t getMarks() const { return Marks; }
  bool hasMark(uint64_t M) const { return (Marks & M) != 0; }
  void addMarks(uint64_t M) const { Marks |= M; }

  /// 定義の無い宣言のインポート（相手の .NLIB の名前）。
  void setImport(StringRef Lib, bool Optional) const {
    Library = Lib;
    ImportFlags = Optional ? NOS_IMPORT_OPTIONAL : 0;
    addMarks(NOS_SYM_IMPORT);
  }
  /// 転送：定義の無い宣言のエクスポートで、相手は転送の先の .NLIB にある。
  void setForward(StringRef Lib) const {
    Library = Lib;
    ImportFlags = 0;
    addMarks(NOS_SYM_EXPORT | NOS_SYM_IMPORT);
  }
  StringRef getLibrary() const { return Library; }
  uint64_t getImportFlags() const { return ImportFlags; }
  bool isForward() const {
    return hasMark(NOS_SYM_EXPORT) && hasMark(NOS_SYM_IMPORT);
  }

  void setShape(StringRef S) const { Shape = S; }
  StringRef getShape() const { return Shape; }

  void setAssumes(StringRef Features) const { Assumes = Features; }
  StringRef getAssumes() const { return Assumes; }

  void setTable(uint64_t T) const { Table = T; }
  uint64_t getTable() const { return Table; }

  void setWrittenName(StringRef N) const { WrittenName = N; }
  /// 名前の表に書く名前。
  StringRef getWrittenName() const {
    return WrittenName.empty() ? getName() : WrittenName;
  }

  /// 定義の塊を、翻訳単位が残る時に残す（@llvm.used、.no_dead_strip）。
  void setKeep() const { Keep = true; }
  bool isKeep() const { return Keep; }
};

} // end namespace llvm

#endif // LLVM_MC_MCSYMBOLNOS_H
