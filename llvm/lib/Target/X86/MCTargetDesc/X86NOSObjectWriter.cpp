//===-- X86NOSObjectWriter.cpp - X86 .NOS Writer --------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOBJ の書き手の x86-64 の部分：アーキテクチャーの名前（docs/nos.md の
// 3.11）、命令が要る機能の名前（X86NOSFeatures）、書き換えの種類（5.4）。
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/X86FixupKinds.h"
#include "MCTargetDesc/X86MCAsmInfo.h"
#include "MCTargetDesc/X86MCTargetDesc.h"
#include "MCTargetDesc/X86NOSFeatures.h"
#include "common/nos_read.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCNOSObjectWriter.h"
#include "llvm/MC/MCSymbolNOS.h"
#include "llvm/MC/MCValue.h"

using namespace llvm;

namespace {

class X86NOSObjectWriter final : public MCNOSObjectTargetWriter {
public:
  StringRef getArchitectureName() const override { return "x86-64"; }

  void addInstructionFeatures(const MCInst &Inst,
                              SmallVectorImpl<StringRef> &Names) const override {
    X86::addNOSFeatures(Inst, Names);
  }

  uint64_t getRelocKind(const MCFixup &Fixup, const MCValue &Target,
                        bool IsPCRel) const override;
};

} // end anonymous namespace

/// 書き換える欄の幅（byte）。書けない欄は 0。
static uint64_t fieldBytes(MCFixupKind Kind) {
  switch (unsigned(Kind)) {
  case FK_Data_8:
    return 8;
  case FK_Data_4:
  case X86::reloc_riprel_4byte:
  case X86::reloc_riprel_4byte_relax:
  case X86::reloc_riprel_4byte_relax_rex:
  case X86::reloc_riprel_4byte_relax_rex2:
  case X86::reloc_riprel_4byte_movq_load:
  case X86::reloc_riprel_4byte_movq_load_rex2:
  case X86::reloc_riprel_4byte_relax_evex:
  case X86::reloc_signed_4byte:
  case X86::reloc_signed_4byte_relax:
  case X86::reloc_branch_4byte_pcrel:
    return 4;
  default:
    return 0;
  }
}

/// 書き換えの種類の決まり：印（記号の後ろの @NOS_…）、pc 相対か、欄の幅。
struct RelocForm {
  X86::Specifier Specifier;
  bool PCRel;
  uint64_t Bytes;
  uint64_t Kind; // enum nos_reloc_kind
};

static constexpr RelocForm RelocForms[] = {
    {X86::S_None, false, 8, NOS_RELOC_ABSOLUTE64},
    {X86::S_None, true, 4, NOS_RELOC_RELATIVE32},
    {X86::S_None, true, 8, NOS_RELOC_RELATIVE64},
    {X86::S_NOS_IMAGE, false, 8, NOS_RELOC_IMAGE64},
    {X86::S_NOS_THREAD32, false, 4, NOS_RELOC_THREAD32},
    {X86::S_NOS_THREAD64, false, 8, NOS_RELOC_THREAD64},
    {X86::S_NOS_WORD, true, 4, NOS_RELOC_WORD_RELATIVE32},
    {X86::S_NOS_THREAD_INDEX, true, 4, NOS_RELOC_THREAD_INDEX_RELATIVE32},
    {X86::S_NOS_THREAD_DIRECT32, false, 4, NOS_RELOC_THREAD_DIRECT32},
};

uint64_t X86NOSObjectWriter::getRelocKind(const MCFixup &Fixup,
                                          const MCValue &Target,
                                          bool IsPCRel) const {
  MCFixupKind Kind = Fixup.getKind();
  // .reloc の指示：種類の番号をそのまま使う（X86AsmBackend::getFixupKind）。
  if (mc::isRelocation(Kind))
    return unsigned(Kind) - FirstLiteralRelocationKind;

  auto Specifier = X86::Specifier(Target.getSpecifier());
  uint64_t Bytes = fieldBytes(Kind);
  for (const RelocForm &Form : RelocForms) {
    if (Form.Specifier != Specifier || Form.PCRel != IsPCRel ||
        Form.Bytes != Bytes)
      continue;
    // 定義の無い名前の旗は、指し方から分かる（docs/nos.md の 5.2）。
    if (const auto *Sym = static_cast<const MCSymbolNOS *>(Target.getAddSym())) {
      if (Form.Kind == NOS_RELOC_THREAD32 || Form.Kind == NOS_RELOC_THREAD64 ||
          Form.Kind == NOS_RELOC_THREAD_DIRECT32)
        Sym->addMarks(NOS_SYM_THREAD);
      if (unsigned(Kind) == X86::reloc_branch_4byte_pcrel)
        Sym->addMarks(NOS_SYM_FUNCTION);
    }
    return Form.Kind;
  }
  reportError(Fixup.getLoc(),
              Twine(".NOS の書き換えの種類で書けない参照（") +
                  (IsPCRel ? "pc 相対、" : "") + Twine(Bytes) + " byte の欄）");
  return 0;
}

std::unique_ptr<MCObjectTargetWriter> llvm::createX86NOSObjectWriter() {
  return std::make_unique<X86NOSObjectWriter>();
}
