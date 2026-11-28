//===- MCSymbolNOS.h --------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOS のオブジェクトのシンボル。値の意味は nos.h の struct nos_symbol が
// 決める。結合（LOCAL・GLOBAL・WEAK）は MCSymbol の外部の印と IsWeak から、
// 種類のうち TLS は置かれたセクションと TLS のリロケーションからも決まる
// （NOSObjectWriter）。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_MC_MCSYMBOLNOS_H
#define LLVM_MC_MCSYMBOLNOS_H

#include "llvm/BinaryFormat/nos.h"
#include "llvm/MC/MCSymbol.h"

namespace llvm {

class MCExpr;

class MCSymbolNOS : public MCSymbol {
  /// .size の式。なければ null。
  const MCExpr *SymbolSize = nullptr;
  /// enum nos_symbol_type の NONE・FUNCTION・DATA・TLS（.type で決まる分）。
  uint8_t Type = NOS_SYMBOL_NONE;
  /// enum nos_visibility。.hidden と .internal で IMAGE になる。
  uint8_t Visibility = NOS_VISIBILITY_EXPORTABLE;
  bool IsWeak = false;
  /// 契約の宣言への参照（nos.h の struct nos_contract_symbol）。プロバイダーが
  /// 空なら無い。文字列は MCContext が持つ。
  StringRef ContractProvider;
  uint32_t ContractMajor = 0;
  uint32_t ContractSince = 0;

public:
  MCSymbolNOS(const MCSymbolTableEntry *Name, bool IsTemporary)
      : MCSymbol(Name, IsTemporary) {}

  const MCExpr *getSize() const { return SymbolSize; }
  void setSize(const MCExpr *Size) { SymbolSize = Size; }

  uint8_t getType() const { return Type; }
  void setType(uint8_t Value) { Type = Value; }

  uint8_t getVisibility() const { return Visibility; }
  void setVisibility(uint8_t Value) { Visibility = Value; }

  bool isWeak() const { return IsWeak; }
  void setWeak(bool Value) { IsWeak = Value; }

  bool hasContract() const { return !ContractProvider.empty(); }
  StringRef getContractProvider() const { return ContractProvider; }
  uint32_t getContractMajor() const { return ContractMajor; }
  uint32_t getContractSince() const { return ContractSince; }
  void setContract(StringRef Provider, uint32_t Major, uint32_t Since) {
    ContractProvider = Provider;
    ContractMajor = Major;
    ContractSince = Since;
  }

  bool isExternal() const { return IsExternal; }
  void setExternal(bool Value) const { IsExternal = Value; }

  /// enum nos_binding。
  uint8_t getBinding() const {
    if (IsWeak)
      return NOS_BINDING_WEAK;
    return IsExternal ? NOS_BINDING_GLOBAL : NOS_BINDING_LOCAL;
  }
};

} // end namespace llvm

#endif
