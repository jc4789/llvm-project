//===-- NOSDump.h - .NOS-specific dumper ------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TOOLS_LLVM_OBJDUMP_NOSDUMP_H
#define LLVM_TOOLS_LLVM_OBJDUMP_NOSDUMP_H

#include "llvm/ADT/SmallVector.h"
#include <memory>

namespace llvm {

class Error;
class raw_ostream;

namespace object {
class NOSObjectFile;
class NOSObjectFileBase;
class RelocationRef;
class SymbolRef;
} // namespace object

namespace objdump {

class Dumper;

/// -p は頭、表、アーキテクチャーと要る機能、領域か塊、インポート、エクスポート、転送、関数の任意の道ほかを、-R はイメージの
/// 読み込みの時にカーネルが書く語を表示する。
std::unique_ptr<Dumper> createNOSDumper(const object::NOSObjectFileBase &Obj);

/// -r の値の欄：相手の名前と加数。
Error getNOSRelocationValueString(const object::NOSObjectFile *Obj,
                                  const object::RelocationRef &Rel,
                                  llvm::SmallVectorImpl<char> &Result);

/// -t の名前の行の後ろに足す、.NOS の名前の中身（呼び出しの形、旗、インポートの相手、道の条件）。
void printNOSSymbolDetails(raw_ostream &OS,
                           const object::NOSObjectFileBase &Obj,
                           const object::SymbolRef &Symbol);

/// -u：巻き戻しの記録（docs/nos.md の 3.8）。
void printNOSUnwindInfo(const object::NOSObjectFileBase *Obj);

} // namespace objdump
} // namespace llvm

#endif // LLVM_TOOLS_LLVM_OBJDUMP_NOSDUMP_H
