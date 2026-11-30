//===- X86NOSObjectWriter.cpp ---------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOS の x86-64 の部分：fixup から enum nos_x86_64_relocation を決め、コンパイル
// の単位の機能を enum nos_x86_64_feature の番号で返す。
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/X86FixupKinds.h"
#include "MCTargetDesc/X86MCAsmInfo.h"
#include "MCTargetDesc/X86MCTargetDesc.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/MC/MCAsmBackend.h"
#include "llvm/MC/MCAssembler.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCNOSObjectWriter.h"
#include "llvm/MC/MCSectionNOS.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/MCSymbolNOS.h"
#include "llvm/MC/MCValue.h"

using namespace llvm;

namespace {

class X86NOSObjectWriter final : public MCNOSObjectTargetWriter {
  const MCSubtargetInfo &STI;

public:
  explicit X86NOSObjectWriter(const MCSubtargetInfo &STI) : STI(STI) {}

  uint32_t getMachine() const override { return NOS_MACHINE_X86_64; }
  std::optional<Relocation>
  getRelocation(const MCFixup &Fixup, const MCValue &Target, bool IsPCRel,
                const MCSectionNOS &FixupSection,
                const MCSymbolNOS *Symbol) const override;
  std::optional<Relocation> getLiteralRelocation(uint32_t Kind) const override;
  SmallVector<uint16_t, 0> getFeatures() const override;
};

} // end anonymous namespace

/// リロケーションの種類の性質。nos.h に無い値は空。
static std::optional<MCNOSObjectTargetWriter::Relocation>
relocation(uint32_t Kind) {
  switch (static_cast<nos_x86_64_relocation>(Kind)) {
  case NOS_X86_64_ABS64:
  case NOS_X86_64_ABS32:
  case NOS_X86_64_ABS32S:
  case NOS_X86_64_PC32:
  case NOS_X86_64_PC64:
  case NOS_X86_64_BRANCH32:
  case NOS_X86_64_SECTION32:
  case NOS_X86_64_SECTION64:
  case NOS_X86_64_IMAGE64:
    return MCNOSObjectTargetWriter::Relocation{Kind, false, false};
  // スロットは参照するシンボルごとにリンカーが作る。
  case NOS_X86_64_SLOT32:
  case NOS_X86_64_SLOT32_LOAD:
  case NOS_X86_64_SLOT32_BRANCH:
    return MCNOSObjectTargetWriter::Relocation{Kind, true, false};
  case NOS_X86_64_TP32:
  case NOS_X86_64_TP_SLOT32:
  case NOS_X86_64_TLS_DESCRIPTOR32:
  case NOS_X86_64_TLS_CALL:
  case NOS_X86_64_TLS_OFFSET32:
  case NOS_X86_64_TLS_OFFSET64:
    return MCNOSObjectTargetWriter::Relocation{Kind, true, true};
  }
  return std::nullopt;
}

std::optional<MCNOSObjectTargetWriter::Relocation>
X86NOSObjectWriter::getLiteralRelocation(uint32_t Kind) const {
  return relocation(Kind);
}

std::optional<MCNOSObjectTargetWriter::Relocation>
X86NOSObjectWriter::getRelocation(const MCFixup &Fixup, const MCValue &Target,
                                  bool IsPCRel,
                                  const MCSectionNOS &FixupSection,
                                  const MCSymbolNOS *Symbol) const {
  unsigned Kind = Fixup.getKind();
  unsigned Bits = Asm->getBackend().getFixupKindInfo(Fixup.getKind()).TargetSize;
  bool IsMovLoad = Kind == X86::reloc_riprel_4byte_movq_load ||
                   Kind == X86::reloc_riprel_4byte_movq_load_rex2;

  // sym@IMGREL：イメージのベースからのオフセット（巻き戻しの表の場所の欄）。
  if (Target.getSpecifier() == MCSymbolRefExpr::VK_COFF_IMGREL32) {
    if (Bits == 64 && !IsPCRel && !Target.getSubSym())
      return relocation(NOS_X86_64_IMAGE64);
    reportError(Fixup.getLoc(), "@IMGREL は、PC 相対でない 64 bit の値に"
                                "だけ書ける（.quad sym@IMGREL）");
    return std::nullopt;
  }

  switch (X86::Specifier(Target.getSpecifier())) {
  case X86::S_None:
    if (Kind == X86::reloc_branch_4byte_pcrel)
      return relocation(NOS_X86_64_BRANCH32);
    // _GLOBAL_OFFSET_TABLE_ への参照（大きいコードモデルの PIC）。
    if (Kind == X86::reloc_global_offset_table)
      break;
    if (IsPCRel) {
      if (Bits == 32)
        return relocation(NOS_X86_64_PC32);
      if (Bits == 64)
        return relocation(NOS_X86_64_PC64);
      break;
    }
    // DWARF の部分から DWARF の部分への参照は、出力のセクションの中の
    // オフセット。
    if (FixupSection.getRole() == NOS_ROLE_DEBUG && Symbol->isInSection() &&
        static_cast<const MCSectionNOS &>(Symbol->getSection()).getRole() ==
            NOS_ROLE_DEBUG) {
      if (Bits == 32)
        return relocation(NOS_X86_64_SECTION32);
      if (Bits == 64)
        return relocation(NOS_X86_64_SECTION64);
      break;
    }
    if (Bits == 64)
      return relocation(NOS_X86_64_ABS64);
    // イメージはどのベースにもマップするので、32 bit の絶対値に入るのは
    // 絶対シンボルだけ。未定義のシンボルはリンカーが確かめる。
    if (Bits == 32 && !Symbol->isInSection())
      return relocation(Kind == X86::reloc_signed_4byte ||
                                Kind == X86::reloc_signed_4byte_relax
                            ? NOS_X86_64_ABS32S
                            : NOS_X86_64_ABS32);
    if (Bits == 32) {
      reportError(Fixup.getLoc(),
                  "イメージの中のアドレスを 32 bit の絶対値にできない（.NOS "
                  "のコードは RIP 相対で書く）");
      return std::nullopt;
    }
    break;
  case X86::S_PLT:
    if (Bits == 32 && IsPCRel)
      return relocation(NOS_X86_64_BRANCH32);
    break;
  case X86::S_GOTPCREL:
    if (Bits == 32 && !Target.getSubSym()) {
      if (Kind == X86::reloc_riprel_4byte_branch)
        return relocation(NOS_X86_64_SLOT32_BRANCH);
      return relocation(IsMovLoad ? NOS_X86_64_SLOT32_LOAD : NOS_X86_64_SLOT32);
    }
    break;
  case X86::S_GOTPCREL_NORELAX:
    if (Bits == 32 && !Target.getSubSym())
      return relocation(NOS_X86_64_SLOT32);
    break;
  case X86::S_TPOFF:
    if (Bits == 32 && !IsPCRel)
      return relocation(NOS_X86_64_TP32);
    break;
  case X86::S_GOTTPOFF:
    if (Bits == 32 && IsPCRel)
      return relocation(NOS_X86_64_TP_SLOT32);
    break;
  case X86::S_TLSDESC:
    // lea rax, [rip + x]（REX.W の形）。disp32 は命令の終わりにあるので、A は
    // −4 だけ（ディスクリプターは変数の先頭を指す）。
    if (Kind != X86::reloc_riprel_4byte &&
        Kind != X86::reloc_riprel_4byte_relax_rex)
      break;
    if (Target.getConstant() != -4) {
      reportError(Fixup.getLoc(),
                  "TLS のディスクリプターの参照に addend は置けない");
      return std::nullopt;
    }
    return relocation(NOS_X86_64_TLS_DESCRIPTOR32);
  case X86::S_TLSCALL:
    if (Kind != FK_NONE)
      break;
    if (Target.getConstant() != 0) {
      reportError(Fixup.getLoc(), "TLS のディスクリプターの呼び出しの印に "
                                  "addend は置けない");
      return std::nullopt;
    }
    return relocation(NOS_X86_64_TLS_CALL);
  case X86::S_DTPOFF:
    if (IsPCRel)
      break;
    if (Bits == 32)
      return relocation(NOS_X86_64_TLS_OFFSET32);
    if (Bits == 64)
      return relocation(NOS_X86_64_TLS_OFFSET64);
    break;
  default:
    break;
  }
  reportError(Fixup.getLoc(), "この参照を表す .NOS のリロケーションが無い");
  return std::nullopt;
}

SmallVector<uint16_t, 0> X86NOSObjectWriter::getFeatures() const {
  // 機能と nos.h の番号。最低要件（x86-64-v4 とカーネルの required）の機能は
  // 番号を持たない。APX の機能は、CPUID の APX_F と APX_NCI_NDD_NF の二つの
  // bit に分かれる（docs/records/nos-20261120/cpuid.md の 8）。
  static constexpr struct {
    unsigned Feature;
    uint16_t Number;
  } Map[] = {
      {X86::FeatureSSE4A, NOS_X86_64_SSE4A},
      {X86::FeatureXSAVEOPT, NOS_X86_64_XSAVEOPT},
      {X86::FeatureXSAVEC, NOS_X86_64_XSAVEC},
      {X86::FeaturePCLMUL, NOS_X86_64_PCLMULQDQ},
      {X86::FeatureAES, NOS_X86_64_AES},
      {X86::FeatureVAES, NOS_X86_64_VAES},
      {X86::FeatureVPCLMULQDQ, NOS_X86_64_VPCLMULQDQ},
      {X86::FeatureGFNI, NOS_X86_64_GFNI},
      {X86::FeatureSHA, NOS_X86_64_SHA},
      {X86::FeatureSHA512, NOS_X86_64_SHA512},
      {X86::FeatureSM3, NOS_X86_64_SM3},
      {X86::FeatureSM4, NOS_X86_64_SM4},
      {X86::FeatureADX, NOS_X86_64_ADX},
      {X86::FeatureRDRAND, NOS_X86_64_RDRAND},
      {X86::FeatureRDSEED, NOS_X86_64_RDSEED},
      {X86::FeaturePRFCHW, NOS_X86_64_PREFETCHW},
      {X86::FeaturePKU, NOS_X86_64_PKU},
      {X86::FeatureCLWB, NOS_X86_64_CLWB},
      {X86::FeatureRDPID, NOS_X86_64_RDPID},
      {X86::FeatureRDPRU, NOS_X86_64_RDPRU},
      {X86::FeatureMWAITX, NOS_X86_64_MWAITX},
      {X86::FeatureCLZERO, NOS_X86_64_CLZERO},
      {X86::FeatureCLDEMOTE, NOS_X86_64_CLDEMOTE},
      {X86::FeatureWAITPKG, NOS_X86_64_WAITPKG},
      {X86::FeatureMOVDIRI, NOS_X86_64_MOVDIRI},
      {X86::FeatureMOVDIR64B, NOS_X86_64_MOVDIR64B},
      {X86::FeatureSERIALIZE, NOS_X86_64_SERIALIZE},
      {X86::FeatureCMPCCXADD, NOS_X86_64_CMPCCXADD},
      {X86::FeatureRAOINT, NOS_X86_64_RAO_INT},
      {X86::FeaturePREFETCHI, NOS_X86_64_PREFETCHI},
      {X86::FeatureMOVRS, NOS_X86_64_MOVRS},
      {X86::FeatureVBMI, NOS_X86_64_AVX512_VBMI},
      {X86::FeatureVBMI2, NOS_X86_64_AVX512_VBMI2},
      {X86::FeatureIFMA, NOS_X86_64_AVX512_IFMA},
      {X86::FeatureVNNI, NOS_X86_64_AVX512_VNNI},
      {X86::FeatureBITALG, NOS_X86_64_AVX512_BITALG},
      {X86::FeatureVPOPCNTDQ, NOS_X86_64_AVX512_VPOPCNTDQ},
      {X86::FeatureBF16, NOS_X86_64_AVX512_BF16},
      {X86::FeatureFP16, NOS_X86_64_AVX512_FP16},
      {X86::FeatureVP2INTERSECT, NOS_X86_64_AVX512_VP2INTERSECT},
      {X86::FeatureAVXVNNI, NOS_X86_64_AVX_VNNI},
      {X86::FeatureAVXIFMA, NOS_X86_64_AVX_IFMA},
      {X86::FeatureAVXVNNIINT8, NOS_X86_64_AVX_VNNI_INT8},
      {X86::FeatureAVXVNNIINT16, NOS_X86_64_AVX_VNNI_INT16},
      {X86::FeatureAVXNECONVERT, NOS_X86_64_AVX_NE_CONVERT},
      {X86::FeatureAMXTILE, NOS_X86_64_AMX_TILE},
      {X86::FeatureAMXINT8, NOS_X86_64_AMX_INT8},
      {X86::FeatureAMXBF16, NOS_X86_64_AMX_BF16},
      {X86::FeatureAMXFP16, NOS_X86_64_AMX_FP16},
      {X86::FeatureAMXCOMPLEX, NOS_X86_64_AMX_COMPLEX},
      {X86::FeatureAMXFP8, NOS_X86_64_AMX_FP8},
      {X86::FeatureAMXMOVRS, NOS_X86_64_AMX_MOVRS},
      {X86::FeatureAMXAVX512, NOS_X86_64_AMX_AVX512},
      {X86::FeatureAVX10_1, NOS_X86_64_AVX10_1},
      {X86::FeatureAVX10_2, NOS_X86_64_AVX10_2},
      {X86::FeatureEGPR, NOS_X86_64_APX_F},
      {X86::FeaturePush2Pop2, NOS_X86_64_APX_F},
      {X86::FeaturePPX, NOS_X86_64_APX_F},
      {X86::FeatureJMPABS, NOS_X86_64_APX_F},
      {X86::FeatureNDD, NOS_X86_64_APX_F},
      {X86::FeatureNDD, NOS_X86_64_APX_NCI_NDD_NF},
      {X86::FeatureNF, NOS_X86_64_APX_F},
      {X86::FeatureNF, NOS_X86_64_APX_NCI_NDD_NF},
      {X86::FeatureCCMP, NOS_X86_64_APX_F},
      {X86::FeatureCCMP, NOS_X86_64_APX_NCI_NDD_NF},
      {X86::FeatureCF, NOS_X86_64_APX_F},
      {X86::FeatureCF, NOS_X86_64_APX_NCI_NDD_NF},
      {X86::FeatureZU, NOS_X86_64_APX_F},
      {X86::FeatureZU, NOS_X86_64_APX_NCI_NDD_NF},
  };

  SmallVector<uint16_t, 0> Features;
  for (const auto &[Feature, Number] : Map)
    if (STI.hasFeature(Feature))
      Features.push_back(Number);
  llvm::sort(Features);
  Features.erase(llvm::unique(Features), Features.end());
  return Features;
}

std::unique_ptr<MCObjectTargetWriter>
llvm::createX86NOSObjectWriter(const MCSubtargetInfo &STI) {
  return std::make_unique<X86NOSObjectWriter>(STI);
}
