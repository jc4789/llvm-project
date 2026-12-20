//===-- X86InstrFeatureNames.td - 命令が要る CPU の機能の名前 -*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 命令ごとに、その命令が要る CPU の機能の名前（docs/nos.md の 3.11、5.1、
// docs/nocturne-native-abi.md の §0）。名前は、作り手の公式の文書が CPUID の欄に
// 付けた名前を小文字にした物で、SDM 第 1 巻（253665-093）21 章の表の Field Name
// を使い、そこに無い欄は、その欄を定義した作り手の文書の名前を使う：Intel の
// ISE（319433-063）、APX（355828-009）、AVX10.2（361050-007）、AMD の APM
// （40332 r4.05）の付録 E、AMD の 69192 r1.00、兆芯の Padlock Instruction Set
// Reference（2026-02-27）。
//
// 命令がどの欄を要るかは、作り手の命令の参照（SDM 第 2 巻と第 3 巻、ISE、APX、
// AVX10.2、APM）の CPUID の欄と例外の条件、SDM 第 1 巻の 15 章と 21 章による。
// x86-64 の下限の名前も書き、下限を除くのは、名前を引く側
// （X86NOSFeatures.cpp）である。
//
// X86NOSFeatureNamesEmitter が、符号化を持つ全部の命令について、述語の名前（機能の
// 述語の組に X86NOSPredicateSetNames があれば、その名前）と、合う
// X86NOSInstrNames の名前の和を作る。述語にも X86NOSInstrNames にも名前が無い
// 命令、名前の宣言が無い述語を持つ命令、合う命令の無い組と正規表現は、誤りに
// なる（docs/nos.md の 3.11）。
//
//===----------------------------------------------------------------------===//

// 述語 Pred の命令が要る機能の名前。
class X86NOSPredicateNames<Predicate pred, list<string> names> {
  Predicate Pred = pred;
  list<string> Names = names;
}

// 機能の名前を持つ述語を、ちょうど Preds の組で持つ命令が要る機能の名前。述語
// ごとの名前の和の代わりに使う。
class X86NOSPredicateSetNames<list<Predicate> preds, list<string> names> {
  list<Predicate> Preds = preds;
  list<string> Names = names;
}

// 名前が Patterns の正規表現のどれかに全体で合う命令が要る機能の名前。述語の
// 名前と、ほかの X86NOSInstrNames の名前に足す。
class X86NOSInstrNames<list<string> names, list<string> patterns> {
  list<string> Names = names;
  list<string> Patterns = patterns;
  // 立っていれば、命令の名前は Names だけで、述語とほかの宣言を使わない
  // （ほかの宣言が合えば誤り）。述語が命令の要る機能と違う所に使う。
  bit IgnorePredicates = false;
}

// 述語の機能を、命令がそのまま要るのではない命令の名前。
class X86NOSInstrOnlyNames<list<string> names, list<string> patterns>
    : X86NOSInstrNames<names, patterns> {
  let IgnorePredicates = true;
}

// 機能を持たない CPU では NOP として動くと作り手の命令の参照が書く命令。
// どの x86-64 の CPU でも動くので、何も要らない。
class X86NOSHintInstrs<list<string> patterns>
    : X86NOSInstrOnlyNames<[], patterns>;

//===----------------------------------------------------------------------===//
// 機能の述語
//===----------------------------------------------------------------------===//

def : X86NOSPredicateNames<HasX87, ["fpu"]>;
def : X86NOSPredicateNames<HasCMOV, ["cmov"]>;
def : X86NOSPredicateNames<HasCX8, ["cmpxchg8b"]>;
def : X86NOSPredicateNames<HasCX16, ["cmpxchg16b"]>;
def : X86NOSPredicateNames<HasLAHFSAHF, ["lahf_sahf_64"]>;
def : X86NOSPredicateNames<HasMMX, ["mmx"]>;
def : X86NOSPredicateNames<HasFXSR, ["fxsr"]>;
def : X86NOSPredicateNames<HasSSE1, ["sse"]>;
def : X86NOSPredicateNames<UseSSE1, ["sse"]>;
// PREFETCHh（PREFETCHNTA、PREFETCHT0〜T2）は、どちらの作り手の命令の参照にも
// CPUID の欄が無い（SDM 第 2 巻の PREFETCHh、APM 第 3 巻の PREFETCHlevel）。
def : X86NOSPredicateNames<HasSSEPrefetch, []>;
def : X86NOSPredicateNames<HasSSE2, ["sse2"]>;
def : X86NOSPredicateNames<UseSSE2, ["sse2"]>;
// MFENCE は SSE2 の命令（SDM 第 2 巻の MFENCE）。
def : X86NOSPredicateNames<HasMFence, ["sse2"]>;
// LFENCE は SSE2、SFENCE は SSE の命令（SDM 第 2 巻の LFENCE、SFENCE）。
def : X86NOSPredicateNames<HasLFence, ["sse2"]>;
def : X86NOSPredicateNames<HasSFence, ["sse"]>;
def : X86NOSPredicateNames<HasSSE3, ["sse3"]>;
def : X86NOSPredicateNames<UseSSE3, ["sse3"]>;
def : X86NOSPredicateNames<HasSSSE3, ["ssse3"]>;
def : X86NOSPredicateNames<UseSSSE3, ["ssse3"]>;
def : X86NOSPredicateNames<UseSSE41, ["sse4_1"]>;
def : X86NOSPredicateNames<UseSSE42, ["sse4_2"]>;
// CRC32 は SSE4.2 の命令（SDM 第 2 巻の CRC32 の例外：CPUID.01H:ECX.SSE4_2）。
def : X86NOSPredicateNames<HasCRC32, ["sse4_2"]>;
def : X86NOSPredicateNames<HasPOPCNT, ["popcnt"]>;
def : X86NOSPredicateNames<HasAES, ["aesni"]>;
def : X86NOSPredicateNames<HasPCLMUL, ["pclmulqdq"]>;
def : X86NOSPredicateNames<HasMOVBE, ["movbe"]>;
def : X86NOSPredicateNames<HasRDRAND, ["rdrand"]>;
def : X86NOSPredicateNames<HasRDSEED, ["rdseed"]>;
def : X86NOSPredicateNames<HasXSAVE, ["xsave"]>;
def : X86NOSPredicateNames<HasXSAVEOPT, ["xsaveopt"]>;
def : X86NOSPredicateNames<HasXSAVEC, ["xsavec"]>;
def : X86NOSPredicateNames<HasXSAVES, ["xsaves"]>;
def : X86NOSPredicateNames<HasAVX, ["avx"]>;
def : X86NOSPredicateNames<UseAVX, ["avx"]>;
def : X86NOSPredicateNames<HasAVX2, ["avx2"]>;
def : X86NOSPredicateNames<HasFMA, ["fma"]>;
def : X86NOSPredicateNames<HasF16C, ["f16c"]>;
def : X86NOSPredicateNames<HasBMI, ["bmi1"]>;
def : X86NOSPredicateNames<HasBMI2, ["bmi2"]>;
def : X86NOSPredicateNames<HasLZCNT, ["lzcnt"]>;
def : X86NOSPredicateNames<HasFSGSBase, ["fsgsbase"]>;
def : X86NOSPredicateNames<HasINVPCID, ["invpcid"]>;
def : X86NOSPredicateNames<HasCLFLUSH, ["clflush"]>;
def : X86NOSPredicateNames<HasCLFLUSHOPT, ["clflushopt"]>;
def : X86NOSPredicateNames<HasCLWB, ["clwb"]>;
def : X86NOSPredicateNames<HasGFNI, ["gfni"]>;
// GFNI の命令の古い形は GFNI（SDM 第 2 巻の GF2P8AFFINEINVQB、GF2P8AFFINEQB、
// GF2P8MULB）。
def : X86NOSPredicateSetNames<[HasGFNI, UseSSE2], ["gfni"]>;
def : X86NOSPredicateNames<HasVAES, ["vaes"]>;
def : X86NOSPredicateNames<HasVPCLMULQDQ, ["vpclmulqdq"]>;
def : X86NOSPredicateNames<HasSHA, ["sha"]>;
def : X86NOSPredicateNames<HasSHA512, ["sha512"]>;
def : X86NOSPredicateNames<HasSM3, ["sm3"]>;
def : X86NOSPredicateNames<HasSM4, ["sm4"]>;
// SHA512、SM3、SM4 の VEX の命令は AVX と共に要る（SDM 第 2 巻の VSHA512MSG1、
// VSHA512MSG2、VSHA512RNDS2、VSM3MSG1、VSM3MSG2、VSM3RNDS2、VSM4KEY4、
// VSM4RNDS4）。
def : X86NOSPredicateSetNames<[HasSHA512], ["avx", "sha512"]>;
def : X86NOSPredicateSetNames<[HasSM3], ["avx", "sm3"]>;
def : X86NOSPredicateSetNames<[HasSM4], ["avx", "sm4"]>;
def : X86NOSPredicateNames<HasRDPID, ["rdpid"]>;
def : X86NOSPredicateNames<HasRTM, ["rtm"]>;
def : X86NOSPredicateNames<HasTSXLDTRK, ["tsxldtrk"]>;
def : X86NOSPredicateNames<HasSERIALIZE, ["serialize"]>;
def : X86NOSPredicateNames<HasHRESET, ["hreset"]>;
def : X86NOSPredicateNames<HasWAITPKG, ["waitpkg"]>;
def : X86NOSPredicateNames<HasMOVDIRI, ["movdiri"]>;
def : X86NOSPredicateNames<HasMOVDIR64B, ["movdir64b"]>;
def : X86NOSPredicateNames<HasENQCMD, ["enqcmd"]>;
def : X86NOSPredicateNames<HasMOVRS, ["movrs"]>;
def : X86NOSPredicateNames<HasPTWRITE, ["ptwrite"]>;
def : X86NOSPredicateNames<HasWBNOINVD, ["wbnoinvd"]>;
def : X86NOSPredicateNames<HasPCONFIG, ["pconfig"]>;
def : X86NOSPredicateNames<HasSGX, ["sgx"]>;
def : X86NOSPredicateNames<HasUINTR, ["uintr"]>;
def : X86NOSPredicateNames<HasUSERMSR, ["user_msr"]>;
def : X86NOSPredicateNames<HasCMPCCXADD, ["cmpccxadd"]>;
def : X86NOSPredicateNames<HasRAOINT, ["rao_int"]>;
// Key Locker の AES の命令と ENCODEKEY は AESKLE（SDM 第 2 巻の AESENC128KL、
// ENCODEKEY128）。LOADIWKEY は下の宣言。
def : X86NOSPredicateNames<HasKL, ["aeskle"]>;
def : X86NOSPredicateNames<HasWIDEKL, ["aes_wide"]>;
def : X86NOSPredicateNames<HasAVXVNNI, ["avx_vnni"]>;
def : X86NOSPredicateNames<HasAVXIFMA, ["avx_ifma"]>;
def : X86NOSPredicateNames<HasAVXNECONVERT, ["avx_ne_convert"]>;
def : X86NOSPredicateNames<HasAVXVNNIINT8, ["avx_vnni_int8"]>;
def : X86NOSPredicateNames<HasAVXVNNIINT16, ["avx_vnni_int16"]>;

// AVX-512。CD、DQ、BW は AVX512F と共に要る（SDM 第 1 巻の 15.3）。AVX512_FP16 は
// AVX512BW を要る（同 15.2.2）。
def : X86NOSPredicateNames<HasAVX512, ["avx512f"]>;
def : X86NOSPredicateNames<HasVLX, ["avx512vl"]>;
// 述語が HasVLX だけの命令は AVX512F の命令で、256 bit と 128 bit の長さでは
// AVX512F と AVX512VL を要る（SDM 第 1 巻の表 15-2）。
def : X86NOSPredicateSetNames<[HasVLX], ["avx512f", "avx512vl"]>;
// VP2INTERSECTD/Q の 256 bit と 128 bit の形は AVX512VL と AVX512_VP2INTERSECT
// （SDM 第 2 巻の VP2INTERSECTD/VP2INTERSECTQ）。
def : X86NOSPredicateSetNames<[HasAVX512, HasVP2INTERSECT, HasVLX],
                              ["avx512_vp2intersect", "avx512vl"]>;
def : X86NOSPredicateNames<HasCDI, ["avx512f", "avx512cd"]>;
def : X86NOSPredicateNames<HasDQI, ["avx512f", "avx512dq"]>;
def : X86NOSPredicateNames<HasBWI, ["avx512f", "avx512bw"]>;
def : X86NOSPredicateNames<HasFP16, ["avx512f", "avx512bw", "avx512_fp16"]>;
def : X86NOSPredicateNames<HasIFMA, ["avx512_ifma"]>;
def : X86NOSPredicateNames<HasVBMI, ["avx512_vbmi"]>;
def : X86NOSPredicateNames<HasVBMI2, ["avx512_vbmi2"]>;
def : X86NOSPredicateNames<HasVNNI, ["avx512_vnni"]>;
def : X86NOSPredicateNames<HasBITALG, ["avx512_bitalg"]>;
def : X86NOSPredicateNames<HasVPOPCNTDQ, ["avx512_vpopcntdq"]>;
def : X86NOSPredicateNames<HasBF16, ["avx512_bf16"]>;
def : X86NOSPredicateNames<HasVP2INTERSECT, ["avx512_vp2intersect"]>;
// 版の数の欄 VECTOR_ISA_VERSION を持つ機能は、版ごとの名前を持つ
// （docs/nocturne-native-abi.md の §0）。
def : X86NOSPredicateNames<HasAVX10_2, ["avx10.2"]>;
// AVX10.2 の VMPSADBW の 256 bit と 128 bit の形は AVX10.2（AVX10.2 の仕様
// 361050-007 の VMPSADBW）。
def : X86NOSPredicateSetNames<[HasAVX10_2, HasVLX], ["avx10.2"]>;
// EVEX の VSM4KEY4、VSM4RNDS4、VMOVRS[B,W,D,Q] は AVX10 と SM4、AVX10 と MOVRS
// （ISE の 2 章と 4 章）。版を書かない AVX10 は、版が 1 以上であること。
def : X86NOSPredicateSetNames<[HasSM4, HasAVX10_2], ["avx10.1", "sm4"]>;
def : X86NOSPredicateSetNames<[HasMOVRS, HasAVX10_2], ["avx10.1", "movrs"]>;

// AMX。
def : X86NOSPredicateNames<HasAMXTILE, ["amx_tile"]>;
def : X86NOSPredicateNames<HasAMXINT8, ["amx_int8"]>;
def : X86NOSPredicateNames<HasAMXBF16, ["amx_bf16"]>;
def : X86NOSPredicateNames<HasAMXFP16, ["amx_fp16"]>;
def : X86NOSPredicateNames<HasAMXCOMPLEX, ["amx_complex"]>;
def : X86NOSPredicateNames<HasAMXFP8, ["amx_fp8"]>;
def : X86NOSPredicateNames<HasAMXMOVRS, ["amx_movrs"]>;
def : X86NOSPredicateNames<HasAMXAVX512, ["amx_avx512"]>;
// AMX-AVX512 の命令は AMX_AVX512（ISE の 3 章）。
def : X86NOSPredicateSetNames<[HasAMXAVX512, HasAVX10_2], ["amx_avx512"]>;

// APX。新しいデータの書き先、{nf}、{zu}、条件の命令は APX_NCI_NDD_NF も要る
// （APX の 3.1.4.3.1 と 6〜8 章の命令ごとの CPUID の欄）。
def : X86NOSPredicateNames<HasEGPR, ["apx_f"]>;
def : X86NOSPredicateNames<HasNDD, ["apx_f", "apx_nci_ndd_nf"]>;
def : X86NOSPredicateNames<HasCF, ["apx_f", "apx_nci_ndd_nf"]>;

// AMD の欄（APM の付録 E）。
def : X86NOSPredicateNames<HasSSE4A, ["sse4a"]>;
def : X86NOSPredicateNames<HasXOP, ["xop"]>;
def : X86NOSPredicateNames<HasFMA4, ["fma4"]>;
def : X86NOSPredicateNames<HasTBM, ["tbm"]>;
def : X86NOSPredicateNames<HasLWP, ["lwp"]>;
def : X86NOSPredicateNames<HasMWAITX, ["monitorx"]>;
def : X86NOSPredicateNames<HasCLZERO, ["clzero"]>;
def : X86NOSPredicateNames<HasRDPRU, ["rdpru"]>;
// AMD の 69192 r1.00：CPUID Fn8000_0021_EAX[AVX512_BMM]。Bit Matrix Multiply は、
// どのベクターの長さも AVX512_BMM だけを要る。
def : X86NOSPredicateNames<HasBMM, ["avx512_bmm"]>;
def : X86NOSPredicateSetNames<[HasBMM, HasVLX], ["avx512_bmm"]>;

//===----------------------------------------------------------------------===//
// 命令の選び方と動く形の述語。CPU の機能を表さない。
//===----------------------------------------------------------------------===//

foreach P = [TruePredicate, In64BitMode, Not64BitMode, In32BitMode, IsLP64,
             NotLP64, OptForSize, UseIncDec, FavorMemIndirectCall,
             NotUseIndirectThunkCalls, ImportCallOptimizationDisabled,
             NoAVX, NoAVX512, NoAVX10_2, NoVLX, NoBWI, NoDQI, NoEGPR, NoNDD,
             NoFMA4, NoNDD_Or_NoMOVBE, NoSSE41_Or_OptForSize, NoVLX_Or_NoBWI,
             NoVLX_Or_NoIFMA, NoVLX_Or_NoVAES, NoVLX_Or_NoVNNI,
             NoVLX_Or_NoVPCLMULQDQ, PreferLegacySetCC,
             PreferNoLegacySetCC] in
  def : X86NOSPredicateNames<P, []>;

//===----------------------------------------------------------------------===//
// CPUID の機能を要らない命令（x86-64 の基本の命令、前置、動く形と特権の段で
// 決まる命令）
//===----------------------------------------------------------------------===//

def : X86NOSInstrNames<[], [
  // 整数の演算、ずらしと回し、ビット、移し、比べ（APX の形は下で足す）。
  "(ADC|ADD|AND|CMP|OR|SBB|SUB|TEST|XOR)(8|16|32|64)[A-Za-z0-9_]*",
  "(DEC|INC|NEG|NOT|MUL|DIV|IDIV|IMUL)(8|16|32|64)[A-Za-z0-9_]*",
  "(RCL|RCR|ROL|ROR|SAR|SHL|SHR|SHLD|SHRD)(8|16|32|64)[A-Za-z0-9_]*",
  "(BT|BTC|BTR|BTS|BSF|BSR)(16|32|64)[a-z0-9]*", "BSWAP(16r_BAD|32r|64r)",
  "LOCK_(ADD|AND|OR|SUB|XOR|DEC|INC|BTC|BTR|BTS)(_RM)?(8|16|32|64)[a-z0-9]*",
  "OR32mi8Locked", "LOCK_PREFIX",
  "(XCHG|XADD|CMPXCHG|LXADD|LCMPXCHG)(8|16|32|64)[a-z0-9]*",
  "MOV(8|16|32|64)[a-z0-9]+(_REV|_alt|_NOREX)?",
  "(MOVSX|MOVZX)(16|32|64)(rm|rr)(8|16|32)(_NOREX)?",
  "LEA(16r|32r|64r|64_8r|64_16r|64_32r)", "CBW", "CWD", "CWDE", "CDQ", "CDQE",
  "CQO", "XLAT", "SETCC(m|r)", "CLC", "STC", "CMC", "CLD", "STD",
  // スタック、分岐、呼び出し。
  "(PUSH|POP)(16|32|64)(i|i8|i32|r|rmm|rmr)", "(PUSHA|POPA)(16|32)",
  "(PUSHF|POPF)(16|32|64)", "(PUSH|POP)(CS|DS|ES|FS|GS|SS)(16|32|64)",
  "ENTER", "LEAVE", "LEAVE64", "CALL(16|32|64)(m|r)(_NT)?", "CALL64pcrel32",
  "CALLpcrel(16|32)", "JMP(16|32|64)(m|r)(_NT|_REX)?", "JMP_(1|2|4)",
  "JCC_(1|2|4)", "JCXZ", "JECXZ", "JRCXZ", "LOOP", "LOOPE", "LOOPNE",
  "(FARCALL|FARJMP)(16i|16m|32i|32m|64m)", "(RET|RETI|LRET|LRETI)(16|32|64)",
  "IRET(16|32|64)", "EH_RETURN(64)?", "INT", "INT3", "INTO", "TRAP",
  "UD1(L|Q|W)(m|r)",
  // 文字列の命令と I/O。
  "(MOVS|STOS|LODS|SCAS|CMPS)(B|W|L|Q)", "(INS|OUTS)(B|W|L)",
  "REP_(MOVS|STOS)(B|W|D|Q)_(32|64)", "(IN|OUT)(8|16|32)(ri|rr|ir)",
  // 前置。XACQUIRE と XRELEASE は、HLE を持たない CPU では前置が無視される
  // （SDM 第 2 巻の XACQUIRE/XRELEASE）。
  "(CS|DS|ES|FS|GS|SS)_PREFIX", "DATA16_PREFIX", "ADDR(16|32)_PREFIX",
  "REX64_PREFIX", "REP_PREFIX", "REPNE_PREFIX", "(XACQUIRE|XRELEASE)_PREFIX",
  // NOP と PAUSE（PAUSE は前の IA-32 の CPU とも互換：SDM 第 2 巻の PAUSE）、
  // PREFETCHh。
  "NOOP", "NOOP(L|Q|W)r?", "PAUSE", "PREFETCH(NTA|T0|T1|T2)",
  // 32 bit と 16 bit の形だけの命令。
  "AAA", "AAD8i8", "AAM8i8", "AAS", "DAA", "DAS", "SALC", "ARPL16(mr|rr)",
  "BOUNDS(16|32)rm", "(LDS|LES)(16|32)rm",
  // システムの命令。
  "(LFS|LGS|LSS)(16|32|64)rm", "(LGDT|LIDT|SGDT|SIDT)(16|32|64)m",
  "(LLDT|LMSW)16(m|r)", "LTR(m|r)", "SLDT(16m|16r|32r|64r)",
  "SMSW(16m|16r|32r|64r)", "STR(16r|32r|64r|m)", "(LAR|LSL)(16|32|64)(rm|rr)",
  "(VERR|VERW)(m|r)", "CLI", "STI", "CLTS", "HLT", "INVD", "WBINVD", "INVLPG",
  "SWAPGS", "CPUID", "RDPMC", "RSM",
  // VMX の non-root と、SVM のゲストで動く命令。ゲストの CPUID は VMX と SVM を
  // 申告しないことがあり、CPU が動く形で決める（SDM 第 3 巻の VMCALL、VMFUNC、
  // TDCALL、APM 第 3 巻の VMMCALL/VMGEXIT。VMGEXIT は、SEV-ES のゲストの外では
  // VMMCALL として動く）。
  "VMCALL", "VMFUNC", "VMMCALL", "VMGEXIT(_F2)?", "TDCALL"
]>;

//===----------------------------------------------------------------------===//
// 述語が名前を表さない命令
//===----------------------------------------------------------------------===//

// x87。FCMOVcc、FCOMI、FUCOMI は FPU と CMOV を要る（SDM 第 1 巻 21 章の CMOV の
// 欄）。FISTTP は SSE3 も要る（SDM 第 2 巻の FISTTP）。
def : X86NOSInstrNames<["fpu"], [
  "F2XM1", "FCOMPP", "FCOS", "FDECSTP", "FINCSTP", "FLDCW16m", "FLDL2E",
  "FLDL2T", "FLDLG2", "FLDLN2", "FLDPI", "FNCLEX", "FNINIT", "FNOP",
  "FNSTCW16m", "FNSTSW16r", "FPATAN", "FPREM", "FPREM1", "FPTAN", "FRNDINT",
  "FSCALE", "FSIN", "FSINCOS", "FXTRACT", "FYL2X", "FYL2XP1", "WAIT",
  "CMOV(B|BE|E|NB|NBE|NE|NP|P)_F"
]>;
def : X86NOSInstrNames<["cmov"], ["(COM|UCOM)_FI(P)?r"]>;
def : X86NOSInstrNames<["sse3"], ["ISTT_FP(16|32|64)m"]>;

// AMD の 3DNow! と、その拡張（APM の付録 D の表 D-1）。
def : X86NOSInstrNames<["3dnow"], [
  "FEMMS", "PAVGUSB(rm|rr)", "PF2ID(rm|rr)", "PFACC(rm|rr)", "PFADD(rm|rr)",
  "PFCMP(EQ|GE|GT)(rm|rr)", "PFMAX(rm|rr)", "PFMIN(rm|rr)", "PFMUL(rm|rr)",
  "PFRCP(rm|rr)", "PFRCPIT(1|2)(rm|rr)", "PFRSQIT1(rm|rr)", "PFRSQRT(rm|rr)",
  "PFSUBR?(rm|rr)", "PI2FD(rm|rr)", "PMULHRW(rm|rr)"
]>;
def : X86NOSInstrNames<["3dnowext"], [
  "PF2IW(rm|rr)", "PFNACC(rm|rr)", "PFPNACC(rm|rr)", "PI2FW(rm|rr)",
  "PSWAPD(rm|rr)"
]>;

// SSE の形で、述語を持たない物。
def : X86NOSInstrNames<["sse"], [
  "LDMXCSR", "STMXCSR", "(SQRT|RCP|RSQRT)SS(m|r)_Int"
]>;
def : X86NOSInstrNames<["sse2"], ["SQRTSD(m|r)_Int"]>;
def : X86NOSInstrNames<["avx"], [
  "V(SQRT|RCP|RSQRT)SS(m|r)(_Int)?", "VSQRTSD(m|r)(_Int)?"
]>;

// 整数の拡張。
def : X86NOSInstrNames<["adx"], ["(ADCX|ADOX)(32|64)(rm|rr)(_EVEX|_ND)?"]>;
def : X86NOSInstrNames<["bmi1"], [
  "(ANDN|BEXTR|BLSI|BLSMSK|BLSR)(32|64)(rm|rr)(_EVEX|_NF)?",
  "TZCNT(16|32|64)(rm|rr)(_EVEX|_NF)?"
]>;
def : X86NOSInstrNames<["bmi2"], [
  "(BZHI|MULX)(32|64)(rm|rr)(_EVEX|_NF)?"
]>;
def : X86NOSInstrNames<["lzcnt"], ["LZCNT(16|32|64)(rm|rr)(_EVEX|_NF)?"]>;
def : X86NOSInstrNames<["popcnt"], ["POPCNT(16|32|64)(rm|rr)(_EVEX|_NF)?"]>;

// 機能の欄の説明が命令を挙げる物（SDM 第 1 巻 21 章の表 21-9、21-10、21-19〜
// 21-25、21-90）。
def : X86NOSInstrNames<["tsc"], ["RDTSC"]>;
def : X86NOSInstrNames<["rdtscp"], ["RDTSCP"]>;
def : X86NOSInstrNames<["msr"], ["RDMSR", "WRMSR"]>;
def : X86NOSInstrNames<["msrlist"], ["RDMSRLIST", "WRMSRLIST"]>;
def : X86NOSInstrNames<["wrmsrns"], ["WRMSRNS"]>;
def : X86NOSInstrNames<["sep"], ["SYSENTER", "SYSEXIT", "SYSEXIT64"]>;
def : X86NOSInstrNames<["syscall_sysret_64"], [
  "SYSCALL", "SYSRET", "SYSRET64"
]>;
def : X86NOSInstrNames<["xsave"], ["XGETBV", "XSETBV"]>;
def : X86NOSInstrNames<["smap"], ["CLAC", "STAC"]>;
def : X86NOSInstrNames<["invpcid"], ["INVPCID64(_EVEX)?"]>;
def : X86NOSInstrNames<["ospke"], ["RDPKRUr", "WRPKRUr"]>;
def : X86NOSInstrNames<["fred"], ["ERETS", "ERETU"]>;
def : X86NOSInstrNames<["lkgs"], ["LKGS16(m|r)"]>;
def : X86NOSInstrNames<["pbndkb"], ["PBNDKB"]>;
def : X86NOSInstrNames<["rtm"], ["XBEGIN_(2|4)"]>;
def : X86NOSInstrNames<["smx"], ["GETSEC"]>;
def : X86NOSInstrNames<["cet_ss"], [
  "CLRSSBSY", "SETSSBSY", "INCSSP(D|Q)", "RSTORSSP", "SAVEPREVSSP",
  "WRU?SS(D|Q)(_EVEX)?"
]>;
// IBHF は BHI_CTRL の命令（CPUID.07H.02H:EDX[4]）。
def : X86NOSInstrNames<["bhi_ctrl"], ["IBHF"]>;

// VMX（SDM 第 3 巻 33.3）。SEAM の命令は VMX の命令（同 33.3 と 35.5）。
def : X86NOSInstrNames<["vmx"], [
  "VMXON", "VMXOFF", "VMLAUNCH", "VMRESUME", "VMCLEARm", "VMPTRLDm",
  "VMPTRSTm", "(VMREAD|VMWRITE)(32|64)(mr|rr|rm)", "(INVEPT|INVVPID)(32|64)",
  "(INVEPT|INVVPID)64_EVEX", "SEAMCALL", "SEAMOPS", "SEAMRET"
]>;

// AMD の SVM と SEV-SNP（APM の付録 D の表 D-1、付録 E の 8000_0001h と
// 8000_001Fh）。STGI は SVM か SKINIT を申告する CPU で動く。
def : X86NOSInstrNames<["svm"], [
  "VMRUN(32|64)", "VMLOAD(32|64)", "VMSAVE(32|64)", "CLGI", "STGI",
  "INVLPGA(32|64)"
]>;
def : X86NOSInstrNames<["skinit"], ["SKINIT"]>;
def : X86NOSInstrNames<["sev-snp"], [
  "PSMASH", "PVALIDATE(32|64)", "RMPADJUST", "RMPUPDATE"
]>;
def : X86NOSInstrNames<["rmpquery"], ["RMPQUERY"]>;
def : X86NOSInstrNames<["invlpgb"], ["INVLPGB(32|64)", "TLBSYNC"]>;
// APM 第 3 巻の MCOMMIT：CPUID Fn8000_0008_EBX[MCOMMIT]。
def : X86NOSInstrNames<["mcommit"], ["MCOMMIT"]>;

//===----------------------------------------------------------------------===//
// APX の形（APX の 6〜9 章の命令ごとの CPUID の欄）
//===----------------------------------------------------------------------===//

// EVEX の map 4 に移した整数の命令は、ND と NF の形に依らず APX_NCI_NDD_NF も
// 要る。
def : X86NOSInstrNames<["apx_f", "apx_nci_ndd_nf"], [
  "(ADC|ADD|AND|OR|SBB|SUB|XOR)(8|16|32|64)[a-z0-9]*_(EVEX|NF|ND|NF_ND)(_REV)?",
  "(DEC|INC|NEG|NOT|MUL|DIV|IDIV|IMUL)(8|16|32|64)[a-z0-9]*_(EVEX|NF|ND|NF_ND)",
  "(RCL|RCR|ROL|ROR|SAR)(8|16|32|64)[a-zA-Z0-9]*_(EVEX|NF|ND|NF_ND)",
  "(SHL|SHR|SHLD|SHRD)(8|16|32|64)[a-zA-Z0-9]*_(EVEX|NF|ND|NF_ND)",
  "(LZCNT|TZCNT|POPCNT)(16|32|64)(rm|rr)_(EVEX|NF)",
  "(ADCX|ADOX)(32|64)(rm|rr)_ND", "IMULZU(16|32|64)[a-z0-9]*",
  "SETCC(m|r)_EVEX", "SETZUCC(m|r)", "CCMP(8|16|32|64)[a-z0-9]*(_REV)?",
  "CTEST(8|16|32|64)[a-z0-9]*"
]>;
// VEX から移した BMI の形、PUSH2 と POP2、PPX の形、JMPABS、EVEX の INVEPT、
// INVVPID、INVPCID は APX_F を要る。BMI の {nf} の形は APX_NCI_NDD_NF も要る。
def : X86NOSInstrNames<["apx_f"], [
  "(ANDN|BEXTR|BLSI|BLSMSK|BLSR|BZHI|MULX)(32|64)(rm|rr)_EVEX",
  "(ADCX|ADOX)(32|64)(rm|rr)_EVEX",
  "PUSH2", "PUSH2P", "POP2", "POP2P", "PUSHP64r", "POPP64r", "JMPABS64i",
  "(INVEPT|INVVPID|INVPCID)64_EVEX"
]>;
def : X86NOSInstrNames<["apx_f", "apx_nci_ndd_nf"], [
  "(ANDN|BEXTR|BLSI|BLSMSK|BLSR|BZHI)(32|64)(rm|rr)_NF"
]>;

//===----------------------------------------------------------------------===//
// 述語が命令の要る機能と違う命令
//===----------------------------------------------------------------------===//

// MONITOR と MWAIT は MONITOR（SDM 第 1 巻 21 章の表 21-9）。
def : X86NOSInstrOnlyNames<["monitor"], ["MONITOR(32|64)rrr", "MWAITrr"]>;
// LOADIWKEY は KEY_LOCKER（SDM 第 2 巻の LOADIWKEY）。
def : X86NOSInstrOnlyNames<["key_locker"], ["LOADIWKEY"]>;
// RDMSR と WRMSRNS の即値の形は MSR_IMM（SDM 第 2 巻の RDMSR と WRMSRNS、APX の
// 6.49 と 6.70）。
def : X86NOSInstrOnlyNames<["msr_imm"], ["RDMSRri", "WRMSRNSir"]>;
def : X86NOSInstrOnlyNames<["apx_f", "msr_imm"], [
  "RDMSRri_EVEX", "WRMSRNSir_EVEX"
]>;
// 0F 0D の PREFETCH、PREFETCHW、PREFETCHWT1 は、AMD では 3DNowPrefetch、LM、
// 3DNow のどれかを申告する CPU で動き（APM 第 3 巻の PREFETCH/PREFETCHW：0F 0D の
// ほかの形は PREFETCH と同じ）、Intel の命令の参照は CPUID による #UD を
// 持たない（SDM 第 2 巻の PREFETCHW、PREFETCHWT1）。LM は SDM の Intel64 の欄。
def : X86NOSInstrOnlyNames<["intel64"], [
  "PREFETCH", "PREFETCHW", "PREFETCHWT1"
]>;
// EVEX の MOVBE は、レジスターの間の形も APX_F と MOVBE（APX の 6.35）。
def : X86NOSInstrOnlyNames<["apx_f", "movbe"], ["MOVBE(16|32|64)rr(_REV)?"]>;

//===----------------------------------------------------------------------===//
// 機能を持たない CPU で NOP として動く命令
//===----------------------------------------------------------------------===//

// SDM 第 2 巻の ENDBR32、ENDBR64、RDSSPD/RDSSPQ、CLDEMOTE、PREFETCHh
// （PREFETCHIT0/1）。
def : X86NOSHintInstrs<[
  "ENDBR32", "ENDBR64", "RDSSP(D|Q)", "CLDEMOTE", "PREFETCHIT(0|1)"
]>;

//===----------------------------------------------------------------------===//
// Padlock（CPUID C000_0001h の EDX）
//===----------------------------------------------------------------------===//

// 兆芯の Padlock Instruction Set Reference は、命令ごとに「存在する」と
// 「使える（enabled）」の二つの欄を定義し、欄に名前を付けない。命令は「使える」
// の欄を要る（同書の注 2）。名前は、欄の説明が挙げる最初の命令の名前を小文字に
// して、説明の語 enabled を付けた物。
// EDX[3]
def : X86NOSInstrNames<["xstore_enabled"], ["XSTORE"]>;
// EDX[7]
def : X86NOSInstrNames<["xcrypt_enabled"], ["XCRYPT(ECB|CBC|CTR|CFB|OFB)"]>;
// EDX[11]
def : X86NOSInstrNames<["xsha1_enabled"], ["XSHA1", "XSHA256"]>;
// EDX[13]
def : X86NOSInstrNames<["montmul_enabled"], ["MONTMUL"]>;
