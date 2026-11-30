//===-- X86NOSObjectWriter.cpp - X86 .NOS Object Writer -------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/X86FixupKinds.h"
#include "MCTargetDesc/X86MCAsmInfo.h"
#include "MCTargetDesc/X86MCTargetDesc.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCNOSObjectWriter.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/MCSymbolNOS.h"
#include "llvm/MC/MCValue.h"
#include <cstdint>
#include <memory>

using namespace llvm;

namespace {

class X86NOSObjectWriter final : public MCNOSObjectTargetWriter {
  SmallVector<uint64_t, 8> Features;

public:
  explicit X86NOSObjectWriter(const MCSubtargetInfo &STI);
  ~X86NOSObjectWriter() override = default;

  uint64_t getRelocKind(const MCFixup &Fixup, const MCValue &Target,
                        bool IsPCRel) const override;

  ArrayRef<uint64_t> getFeatures() const override { return Features; }
};

} // end anonymous namespace

X86NOSObjectWriter::X86NOSObjectWriter(const MCSubtargetInfo &STI)
    : MCNOSObjectTargetWriter(NOS_MACHINE_X86_64) {
  auto addIf = [&](unsigned FeatureBit, uint64_t NosFeature) {
    if (STI.hasFeature(FeatureBit))
      Features.push_back(NosFeature);
  };

  // Extra CPU features above the x86-64-v4 baseline (nos.h enum nos_x86_64_feature).
  addIf(X86::FeatureSSE4A, NOS_X86_64_SSE4A);
  addIf(X86::FeatureXSAVEOPT, NOS_X86_64_XSAVEOPT);
  addIf(X86::FeatureXSAVEC, NOS_X86_64_XSAVEC);
  addIf(X86::FeaturePCLMUL, NOS_X86_64_PCLMULQDQ);
  addIf(X86::FeatureAES, NOS_X86_64_AES);
  addIf(X86::FeatureVAES, NOS_X86_64_VAES);
  addIf(X86::FeatureVPCLMULQDQ, NOS_X86_64_VPCLMULQDQ);
  addIf(X86::FeatureGFNI, NOS_X86_64_GFNI);
  addIf(X86::FeatureSHA, NOS_X86_64_SHA);
  addIf(X86::FeatureSHA512, NOS_X86_64_SHA512);
  addIf(X86::FeatureSM3, NOS_X86_64_SM3);
  addIf(X86::FeatureSM4, NOS_X86_64_SM4);
  addIf(X86::FeatureADX, NOS_X86_64_ADX);
  addIf(X86::FeatureRDRAND, NOS_X86_64_RDRAND);
  addIf(X86::FeatureRDSEED, NOS_X86_64_RDSEED);
  addIf(X86::FeaturePRFCHW, NOS_X86_64_PREFETCHW);
  addIf(X86::FeaturePKU, NOS_X86_64_PKU);
  addIf(X86::FeatureCLWB, NOS_X86_64_CLWB);
  addIf(X86::FeatureRDPID, NOS_X86_64_RDPID);
  addIf(X86::FeatureRDPRU, NOS_X86_64_RDPRU);
  addIf(X86::FeatureMWAITX, NOS_X86_64_MWAITX);
  addIf(X86::FeatureCLZERO, NOS_X86_64_CLZERO);
  addIf(X86::FeatureCLDEMOTE, NOS_X86_64_CLDEMOTE);
  addIf(X86::FeatureWAITPKG, NOS_X86_64_WAITPKG);
  addIf(X86::FeatureMOVDIRI, NOS_X86_64_MOVDIRI);
  addIf(X86::FeatureMOVDIR64B, NOS_X86_64_MOVDIR64B);
  addIf(X86::FeatureSERIALIZE, NOS_X86_64_SERIALIZE);
  addIf(X86::FeatureCMPCCXADD, NOS_X86_64_CMPCCXADD);
  addIf(X86::FeatureRAOINT, NOS_X86_64_RAO_INT);
  addIf(X86::FeaturePREFETCHI, NOS_X86_64_PREFETCHI);
  addIf(X86::FeatureMOVRS, NOS_X86_64_MOVRS);
  addIf(X86::FeatureVBMI, NOS_X86_64_AVX512_VBMI);
  addIf(X86::FeatureVBMI2, NOS_X86_64_AVX512_VBMI2);
  addIf(X86::FeatureIFMA, NOS_X86_64_AVX512_IFMA);
  addIf(X86::FeatureVNNI, NOS_X86_64_AVX512_VNNI);
  addIf(X86::FeatureBITALG, NOS_X86_64_AVX512_BITALG);
  addIf(X86::FeatureVPOPCNTDQ, NOS_X86_64_AVX512_VPOPCNTDQ);
  addIf(X86::FeatureBF16, NOS_X86_64_AVX512_BF16);
  addIf(X86::FeatureFP16, NOS_X86_64_AVX512_FP16);
  addIf(X86::FeatureVP2INTERSECT, NOS_X86_64_AVX512_VP2INTERSECT);
  addIf(X86::FeatureAVXVNNI, NOS_X86_64_AVX_VNNI);
  addIf(X86::FeatureAVXIFMA, NOS_X86_64_AVX_IFMA);
  addIf(X86::FeatureAVXVNNIINT8, NOS_X86_64_AVX_VNNI_INT8);
  addIf(X86::FeatureAVXVNNIINT16, NOS_X86_64_AVX_VNNI_INT16);
  addIf(X86::FeatureAVXNECONVERT, NOS_X86_64_AVX_NE_CONVERT);
  addIf(X86::FeatureAMXTILE, NOS_X86_64_AMX_TILE);
  addIf(X86::FeatureAMXINT8, NOS_X86_64_AMX_INT8);
  addIf(X86::FeatureAMXBF16, NOS_X86_64_AMX_BF16);
  addIf(X86::FeatureAMXFP16, NOS_X86_64_AMX_FP16);
  addIf(X86::FeatureAMXCOMPLEX, NOS_X86_64_AMX_COMPLEX);
  addIf(X86::FeatureAMXFP8, NOS_X86_64_AMX_FP8);
  addIf(X86::FeatureAMXMOVRS, NOS_X86_64_AMX_MOVRS);
  addIf(X86::FeatureAMXAVX512, NOS_X86_64_AMX_AVX512);
  addIf(X86::FeatureAVX10_1, NOS_X86_64_AVX10_1);
  addIf(X86::FeatureAVX10_2, NOS_X86_64_AVX10_2);
  if (STI.hasFeature(X86::FeatureEGPR) ||
      STI.hasFeature(X86::FeaturePush2Pop2) ||
      STI.hasFeature(X86::FeaturePPX) || STI.hasFeature(X86::FeatureCCMP) ||
      STI.hasFeature(X86::FeatureCF) || STI.hasFeature(X86::FeatureZU) ||
      STI.hasFeature(X86::FeatureJMPABS))
    Features.push_back(NOS_X86_64_APX_F);
  if (STI.hasFeature(X86::FeatureNDD) || STI.hasFeature(X86::FeatureNF))
    Features.push_back(NOS_X86_64_APX_NCI_NDD_NF);
}

static unsigned getFixupWidth(MCFixupKind Kind) {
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

uint64_t X86NOSObjectWriter::getRelocKind(const MCFixup &Fixup,
                                          const MCValue &Target,
                                          bool IsPCRel) const {
  MCFixupKind Kind = Fixup.getKind();
  if (mc::isRelocation(Kind)) {
    uint64_t Raw = unsigned(Kind) - FirstLiteralRelocationKind;
    if (Raw >= NOS_RELOC_ABSOLUTE64 && Raw <= NOS_RELOC_THREAD_INDEX_RELATIVE32)
      return Raw;
    reportError(Fixup.getLoc(), "unknown .NOS relocation kind");
    return 0;
  }

  auto Specifier = X86::Specifier(Target.getSpecifier());
  if (const auto *Sym =
          static_cast<const MCSymbolNOS *>(Target.getAddSym())) {
    if (Specifier == X86::S_NOS_THREAD32 || Specifier == X86::S_NOS_THREAD64 ||
        Specifier == X86::S_TPOFF || Specifier == X86::S_DTPOFF)
      Sym->setThread();
    if (unsigned(Kind) == X86::reloc_branch_4byte_pcrel)
      Sym->setFunction();
  }

  unsigned Width = getFixupWidth(Kind);

  switch (Specifier) {
  case X86::S_NOS_HEADER:
    if (Width == 8 && !IsPCRel)
      return NOS_RELOC_HEADER64;
    reportError(Fixup.getLoc(), "NOS_RELOC_HEADER64 requires an 8-byte slot");
    return 0;

  case X86::S_NOS_THREAD_INDEX:
    if (Width == 4 && IsPCRel)
      return NOS_RELOC_THREAD_INDEX_RELATIVE32;
    reportError(Fixup.getLoc(),
                "NOS_RELOC_THREAD_INDEX_RELATIVE32 requires a 4-byte RIP-relative field");
    return 0;

  case X86::S_NOS_IMPORT:
  case X86::S_GOTPCREL:
  case X86::S_GOTPCREL_NORELAX:
    if (Width == 4 && IsPCRel)
      return NOS_RELOC_IMPORT_RELATIVE32;
    reportError(Fixup.getLoc(),
                "NOS_RELOC_IMPORT_RELATIVE32 requires a 4-byte RIP-relative field");
    return 0;

  case X86::S_NOS_IMAGE:
  case MCSymbolRefExpr::VK_COFF_IMGREL32:
    if (Width == 8 && !IsPCRel)
      return NOS_RELOC_IMAGE64;
    reportError(Fixup.getLoc(), "NOS_RELOC_IMAGE64 requires an 8-byte field");
    return 0;

  case X86::S_NOS_THREAD32:
    if (Width == 4 && !IsPCRel)
      return NOS_RELOC_THREAD32;
    reportError(Fixup.getLoc(), "NOS_RELOC_THREAD32 requires a 4-byte field");
    return 0;

  case X86::S_NOS_THREAD64:
    if (Width == 8 && !IsPCRel)
      return NOS_RELOC_THREAD64;
    reportError(Fixup.getLoc(), "NOS_RELOC_THREAD64 requires an 8-byte field");
    return 0;

  case X86::S_TPOFF:
  case X86::S_DTPOFF:
    if (!IsPCRel) {
      if (Width == 4)
        return NOS_RELOC_THREAD32;
      if (Width == 8)
        return NOS_RELOC_THREAD64;
    }
    reportError(Fixup.getLoc(), "unsupported TLS relocation for .NOS");
    return 0;

  case X86::S_None:
  case X86::S_PLT:
    if (IsPCRel && Width == 4)
      return NOS_RELOC_RELATIVE32;
    if (!IsPCRel && Width == 8 && Specifier == X86::S_None)
      return NOS_RELOC_ABSOLUTE64;
    reportError(Fixup.getLoc(), "unsupported relocation for .NOS");
    return 0;

  default:
    reportError(Fixup.getLoc(), "unsupported relocation specifier for .NOS");
    return 0;
  }
}

std::unique_ptr<MCObjectTargetWriter>
llvm::createX86NOSObjectWriter(const MCSubtargetInfo &STI) {
  return std::make_unique<X86NOSObjectWriter>(STI);
}
