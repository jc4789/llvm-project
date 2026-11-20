//===-- NOSDump.cpp - .NOS-specific dumper ----------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// llvm-objdump の .NOS（オブジェクトとイメージのスライス）のリロケーションの値の
/// 表示。
///
//===----------------------------------------------------------------------===//

#include "NOSDump.h"

#include "llvm-objdump.h"
#include "llvm/Demangle/Demangle.h"
#include "llvm/Object/NOS.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;
using namespace llvm::object;

/// シンボルの名前（セクションのシンボルはセクションの名前）と、0 でない A。シンボルの
/// 無いリロケーション（イメージのベースリロケーション）は、ベース 0 での値。
Error objdump::getNOSRelocationValueString(const NOSObjectFileBase *Obj,
                                           const RelocationRef &RelRef,
                                           SmallVectorImpl<char> &Result) {
  int64_t Addend = Obj->getRelocationAddend(RelRef.getRawDataRefImpl());
  std::string FmtBuf;
  raw_string_ostream Fmt(FmtBuf);
  symbol_iterator SI = RelRef.getSymbol();
  if (SI == Obj->symbol_end()) {
    Fmt << format("0x%" PRIx64, static_cast<uint64_t>(Addend));
  } else {
    Expected<SymbolRef::Type> Type = SI->getType();
    if (!Type)
      return Type.takeError();
    if (*Type == SymbolRef::ST_Debug) {
      Expected<section_iterator> Sec = SI->getSection();
      if (!Sec)
        return Sec.takeError();
      Expected<StringRef> Name = (*Sec)->getName();
      if (!Name)
        return Name.takeError();
      Fmt << *Name;
    } else {
      Expected<StringRef> Name = SI->getName();
      if (!Name)
        return Name.takeError();
      Fmt << (Demangle ? demangle(*Name) : *Name);
    }
    if (Addend != 0)
      Fmt << (Addend < 0 ? "-" : "+")
          << format("0x%" PRIx64, Addend < 0 ? -static_cast<uint64_t>(Addend)
                                            : static_cast<uint64_t>(Addend));
  }
  Result.append(FmtBuf.begin(), FmtBuf.end());
  return Error::success();
}
