//===- MCNOSObjectWriter.h --------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_MC_MCNOSOBJECTWRITER_H
#define LLVM_MC_MCNOSOBJECTWRITER_H

#include "llvm/ADT/SmallVector.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/Support/Compiler.h"
#include <cstdint>
#include <memory>
#include <optional>

namespace llvm {

class MCFixup;
class MCSectionNOS;
class MCSymbolNOS;
class MCValue;
class raw_pwrite_stream;

/// .NOS のオブジェクトの、アーキテクチャごとの部分：fixup からリロケーションの
/// 種類（nos.h のアーキテクチャごとの enum）を決め、コードが要求する機能を返す。
class LLVM_ABI MCNOSObjectTargetWriter : public MCObjectTargetWriter {
public:
  struct Relocation {
    uint32_t Kind = 0;
    /// 値がシンボルごとにリンカーが作るもの（スロット、ディスクリプター）か
    /// TLS のオフセットで、セクションの先頭と addend に置き換えられない。
    bool NeedsSymbol = false;
    /// シンボルが TLS のもの（シンボルの種類が NOS_SYMBOL_TLS になる）。
    bool IsTLS = false;
  };

  ~MCNOSObjectTargetWriter() override;

  Triple::ObjectFormatType getFormat() const override { return Triple::NOS; }
  static bool classof(const MCObjectTargetWriter *W) {
    return W->getFormat() == Triple::NOS;
  }

  /// enum nos_machine。
  virtual uint32_t getMachine() const = 0;

  /// IsPCRel は、値がリロケーションの場所からの差（PC 相対の fixup か、
  /// fixup のセクションのシンボルを引く式）であること。Symbol は値の
  /// シンボル（null なら絶対値）。表せない fixup はエラーを報告して空を返す。
  virtual std::optional<Relocation>
  getRelocation(const MCFixup &Fixup, const MCValue &Target, bool IsPCRel,
                const MCSectionNOS &FixupSection,
                const MCSymbolNOS *Symbol) const = 0;

  /// .reloc で番号を書いたリロケーション。知らない番号は空。
  virtual std::optional<Relocation> getLiteralRelocation(uint32_t Kind) const = 0;

  /// コードが要求する機能（最低要件を超える分、アーキテクチャごとの enum）。
  /// 昇順で重複しない。
  virtual SmallVector<uint16_t, 0> getFeatures() const = 0;
};

/// .NOS のオブジェクトの書き手。
LLVM_ABI std::unique_ptr<MCObjectWriter>
createNOSObjectWriter(std::unique_ptr<MCNOSObjectTargetWriter> MOTW,
                      raw_pwrite_stream &OS);

} // namespace llvm

#endif
