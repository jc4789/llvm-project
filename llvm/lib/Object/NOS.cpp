//===- NOS.cpp - Common Nocturne .NOS/.NOBJ helpers -----------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/Object/NOS.h"
#include "llvm/BinaryFormat/Magic.h"
#include "llvm/Object/Error.h"

using namespace llvm;
using namespace llvm::object;

StringRef NOSObjectFileBase::getFileFormatName() const {
  switch (getNOSMachine()) {
  case NOS_MACHINE_X86_64:
    return "NOS-x86-64";
  default:
    return "NOS-unknown";
  }
}

Triple::ArchType NOSObjectFileBase::getArch() const {
  switch (getNOSMachine()) {
  case NOS_MACHINE_X86_64:
    return Triple::x86_64;
  default:
    return Triple::UnknownArch;
  }
}

static void addNOSX86_64Feature(SubtargetFeatures &Features, uint64_t Feature) {
  switch (Feature) {
  case NOS_X86_64_SSE4A:
    Features.AddFeature("sse4a");
    break;
  case NOS_X86_64_XSAVEOPT:
    Features.AddFeature("xsaveopt");
    break;
  case NOS_X86_64_XSAVEC:
    Features.AddFeature("xsavec");
    break;
  case NOS_X86_64_PCLMULQDQ:
    Features.AddFeature("pclmul");
    break;
  case NOS_X86_64_AES:
    Features.AddFeature("aes");
    break;
  case NOS_X86_64_VAES:
    Features.AddFeature("vaes");
    break;
  case NOS_X86_64_VPCLMULQDQ:
    Features.AddFeature("vpclmulqdq");
    break;
  case NOS_X86_64_GFNI:
    Features.AddFeature("gfni");
    break;
  case NOS_X86_64_SHA:
    Features.AddFeature("sha");
    break;
  case NOS_X86_64_SHA512:
    Features.AddFeature("sha512");
    break;
  case NOS_X86_64_SM3:
    Features.AddFeature("sm3");
    break;
  case NOS_X86_64_SM4:
    Features.AddFeature("sm4");
    break;
  case NOS_X86_64_ADX:
    Features.AddFeature("adx");
    break;
  case NOS_X86_64_RDRAND:
    Features.AddFeature("rdrnd");
    break;
  case NOS_X86_64_RDSEED:
    Features.AddFeature("rdseed");
    break;
  case NOS_X86_64_PREFETCHW:
    Features.AddFeature("prfchw");
    break;
  case NOS_X86_64_PKU:
    Features.AddFeature("pku");
    break;
  case NOS_X86_64_CLWB:
    Features.AddFeature("clwb");
    break;
  case NOS_X86_64_RDPID:
    Features.AddFeature("rdpid");
    break;
  case NOS_X86_64_RDPRU:
    Features.AddFeature("rdpru");
    break;
  case NOS_X86_64_MWAITX:
    Features.AddFeature("mwaitx");
    break;
  case NOS_X86_64_CLZERO:
    Features.AddFeature("clzero");
    break;
  case NOS_X86_64_CLDEMOTE:
    Features.AddFeature("cldemote");
    break;
  case NOS_X86_64_WAITPKG:
    Features.AddFeature("waitpkg");
    break;
  case NOS_X86_64_MOVDIRI:
    Features.AddFeature("movdiri");
    break;
  case NOS_X86_64_MOVDIR64B:
    Features.AddFeature("movdir64b");
    break;
  case NOS_X86_64_SERIALIZE:
    Features.AddFeature("serialize");
    break;
  case NOS_X86_64_CMPCCXADD:
    Features.AddFeature("cmpccxadd");
    break;
  case NOS_X86_64_RAO_INT:
    Features.AddFeature("raoint");
    break;
  case NOS_X86_64_PREFETCHI:
    Features.AddFeature("prefetchi");
    break;
  case NOS_X86_64_MOVRS:
    Features.AddFeature("movrs");
    break;
  case NOS_X86_64_AVX512_VBMI:
    Features.AddFeature("avx512vbmi");
    break;
  case NOS_X86_64_AVX512_VBMI2:
    Features.AddFeature("avx512vbmi2");
    break;
  case NOS_X86_64_AVX512_IFMA:
    Features.AddFeature("avx512ifma");
    break;
  case NOS_X86_64_AVX512_VNNI:
    Features.AddFeature("avx512vnni");
    break;
  case NOS_X86_64_AVX512_BITALG:
    Features.AddFeature("avx512bitalg");
    break;
  case NOS_X86_64_AVX512_VPOPCNTDQ:
    Features.AddFeature("avx512vpopcntdq");
    break;
  case NOS_X86_64_AVX512_BF16:
    Features.AddFeature("avx512bf16");
    break;
  case NOS_X86_64_AVX512_FP16:
    Features.AddFeature("avx512fp16");
    break;
  case NOS_X86_64_AVX512_VP2INTERSECT:
    Features.AddFeature("avx512vp2intersect");
    break;
  case NOS_X86_64_AVX_VNNI:
    Features.AddFeature("avxvnni");
    break;
  case NOS_X86_64_AVX_IFMA:
    Features.AddFeature("avxifma");
    break;
  case NOS_X86_64_AVX_VNNI_INT8:
    Features.AddFeature("avxvnniint8");
    break;
  case NOS_X86_64_AVX_VNNI_INT16:
    Features.AddFeature("avxvnniint16");
    break;
  case NOS_X86_64_AVX_NE_CONVERT:
    Features.AddFeature("avxneconvert");
    break;
  case NOS_X86_64_AMX_TILE:
    Features.AddFeature("amx-tile");
    break;
  case NOS_X86_64_AMX_INT8:
    Features.AddFeature("amx-int8");
    break;
  case NOS_X86_64_AMX_BF16:
    Features.AddFeature("amx-bf16");
    break;
  case NOS_X86_64_AMX_FP16:
    Features.AddFeature("amx-fp16");
    break;
  case NOS_X86_64_AMX_COMPLEX:
    Features.AddFeature("amx-complex");
    break;
  case NOS_X86_64_AMX_FP8:
    Features.AddFeature("amx-fp8");
    break;
  case NOS_X86_64_AMX_MOVRS:
    Features.AddFeature("amx-movrs");
    break;
  case NOS_X86_64_AMX_AVX512:
    Features.AddFeature("amx-avx512");
    break;
  case NOS_X86_64_AVX10_1:
    Features.AddFeature("avx10.1");
    break;
  case NOS_X86_64_AVX10_2:
    Features.AddFeature("avx10.2");
    break;
  case NOS_X86_64_APX_F:
    Features.AddFeature("egpr");
    Features.AddFeature("push2pop2");
    Features.AddFeature("ppx");
    Features.AddFeature("ndd");
    Features.AddFeature("ccmp");
    Features.AddFeature("nf");
    Features.AddFeature("cf");
    Features.AddFeature("zu");
    break;
  case NOS_X86_64_APX_NCI_NDD_NF:
    Features.AddFeature("ndd");
    Features.AddFeature("nf");
    break;
  default:
    // Unknown future feature numbers are ignored when disassembling.
    break;
  }
}

Expected<SubtargetFeatures> NOSObjectFileBase::getFeatures() const {
  SubtargetFeatures Features;
  if (getNOSMachine() == NOS_MACHINE_X86_64) {
    // Nocturne baseline: x86-64-v4 + FSGSBASE / INVPCID / XSAVES / SHSTK.
    static constexpr const char *BaselineFeatures[] = {
        "64bit",     "cx16",      "sahf",     "popcnt",   "sse4.2",
        "avx",       "avx2",      "fma",      "f16c",     "bmi",
        "bmi2",      "lzcnt",     "movbe",    "avx512f",  "avx512bw",
        "avx512cd",  "avx512dq",  "avx512vl", "fsgsbase", "invpcid",
        "xsave",     "xsaves",    "shstk",
    };
    for (const char *F : BaselineFeatures)
      Features.AddFeature(F);
    for (uint64_t F : getNOSFeatures())
      addNOSX86_64Feature(Features, F);
  }
  return Features;
}

Expected<std::unique_ptr<ObjectFile>>
llvm::object::createNOSObjectFile(MemoryBufferRef Source) {
  switch (identify_magic(Source.getBuffer())) {
  case file_magic::nos_object:
    return NOSObjectFile::create(Source);
  case file_magic::nos_image:
    return NOSImageFile::create(Source);
  default:
    return errorCodeToError(object_error::invalid_file_type);
  }
}

Expected<std::unique_ptr<Binary>>
llvm::object::createNOSBinary(MemoryBufferRef Source) {
  return createNOSObjectFile(Source);
}

StringRef llvm::object::getNOSRelocationTypeName(uint64_t Kind) {
  switch (Kind) {
  case NOS_RELOC_ABSOLUTE64:
    return "NOS_RELOC_ABSOLUTE64";
  case NOS_RELOC_RELATIVE32:
    return "NOS_RELOC_RELATIVE32";
  case NOS_RELOC_IMAGE64:
    return "NOS_RELOC_IMAGE64";
  case NOS_RELOC_THREAD32:
    return "NOS_RELOC_THREAD32";
  case NOS_RELOC_THREAD64:
    return "NOS_RELOC_THREAD64";
  case NOS_RELOC_IMPORT_RELATIVE32:
    return "NOS_RELOC_IMPORT_RELATIVE32";
  case NOS_RELOC_THREAD_INDEX_RELATIVE32:
    return "NOS_RELOC_THREAD_INDEX_RELATIVE32";
  case NOS_RELOC_RELATIVE64:
    return "NOS_RELOC_RELATIVE64";
  case NOS_RELOC_THREAD_DIRECT32:
    return "NOS_RELOC_THREAD_DIRECT32";
  default:
    return "NOS_RELOC_UNKNOWN";
  }
}

StringRef llvm::object::getNOSKindName(uint64_t Kind) {
  switch (Kind) {
  case NOS_KIND_PROGRAM:
    return "PROGRAM";
  case NOS_KIND_LIBRARY:
    return "LIBRARY";
  case NOS_KIND_DRIVER:
    return "DRIVER";
  case NOS_KIND_KERNEL:
    return "KERNEL";
  case NOS_KIND_OBJECT:
    return "OBJECT";
  case NOS_KIND_DEBUG:
    return "DEBUG";
  default:
    return "UNKNOWN";
  }
}

StringRef llvm::object::getNOSChunkKindName(uint64_t Kind) {
  switch (Kind) {
  case NOS_CHUNK_CODE:
    return "CODE";
  case NOS_CHUNK_CONSTANT:
    return "CONSTANT";
  case NOS_CHUNK_DATA:
    return "DATA";
  case NOS_CHUNK_ZERO:
    return "ZERO";
  case NOS_CHUNK_THREAD_DATA:
    return "THREAD_DATA";
  case NOS_CHUNK_THREAD_ZERO:
    return "THREAD_ZERO";
  case NOS_CHUNK_CONSTRUCTORS:
    return "CONSTRUCTORS";
  case NOS_CHUNK_UNWIND:
    return "UNWIND";
  case NOS_CHUNK_ATTACHED:
    return "ATTACHED";
  default:
    return "UNKNOWN";
  }
}

StringRef llvm::object::getNOSRegionKindName(uint64_t Kind) {
  switch (Kind) {
  case NOS_REGION_CODE:
    return "CODE";
  case NOS_REGION_CONSTANT:
    return "CONSTANT";
  case NOS_REGION_BOUND:
    return "BOUND";
  case NOS_REGION_DATA:
    return "DATA";
  case NOS_REGION_DATA_BOUND:
    return "DATA_BOUND";
  case NOS_REGION_ZERO:
    return "ZERO";
  default:
    return "UNKNOWN";
  }
}

StringRef llvm::object::getNOSTableKindName(uint64_t Kind) {
  switch (Kind) {
  case NOS_TABLE_STRINGS:
    return "STRINGS";
  case NOS_TABLE_SHAPES:
    return "SHAPES";
  case NOS_TABLE_ADDRESS_MAP:
    return "ADDRESS_MAP";
  case NOS_TABLE_ADDRESS_LIST:
    return "ADDRESS_LIST";
  case NOS_TABLE_LIBRARIES:
    return "LIBRARIES";
  case NOS_TABLE_IMPORTS:
    return "IMPORTS";
  case NOS_TABLE_EXPORTS:
    return "EXPORTS";
  case NOS_TABLE_EXPORT_INDEX:
    return "EXPORT_INDEX";
  case NOS_TABLE_FORWARDS:
    return "FORWARDS";
  case NOS_TABLE_THREAD:
    return "THREAD";
  case NOS_TABLE_CONSTRUCTORS:
    return "CONSTRUCTORS";
  case NOS_TABLE_UNWIND:
    return "UNWIND";
  case NOS_TABLE_UNWIND_DESCS:
    return "UNWIND_DESCS";
  case NOS_TABLE_ATTACHED:
    return "ATTACHED";
  case NOS_TABLE_DEBUG_ID:
    return "DEBUG_ID";
  case NOS_TABLE_PROVENANCE:
    return "PROVENANCE";
  case NOS_TABLE_DRIVER:
    return "DRIVER";
  case NOS_TABLE_DRIVER_RULES:
    return "DRIVER_RULES";
  case NOS_TABLE_KERNEL:
    return "KERNEL";
  default:
    return "UNKNOWN";
  }
}
