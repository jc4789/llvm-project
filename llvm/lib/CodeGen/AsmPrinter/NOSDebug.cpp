//===- NOSDebug.cpp - .NOS のデバッグ情報 ---------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "NOSDebug.h"
#include "common/nos.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/CodeGen/AsmPrinter.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstr.h"
#include "llvm/Demangle/Demangle.h"
#include "llvm/IR/DebugInfoMetadata.h"
#include "llvm/IR/Module.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/Support/Path.h"

using namespace llvm;

/// ソースのファイルの完全パス（docs/nos.md の 10 章の NAMES）。
static std::string filePath(const DIFile *File) {
  if (!File)
    return std::string();
  StringRef Name = File->getFilename();
  if (sys::path::is_absolute(Name) || File->getDirectory().empty())
    return Name.str();
  SmallString<256> Path(File->getDirectory());
  sys::path::append(Path, Name);
  return std::string(Path);
}

/// 関数の名前を、名前空間とクラスで修飾して書く（符号化した名前を持たない
/// 時）。
static void appendScope(const DIScope *Scope, std::string &Out) {
  if (!Scope || isa<DIFile>(Scope) || isa<DICompileUnit>(Scope))
    return;
  appendScope(Scope->getScope(), Out);
  StringRef Name = Scope->getName();
  if (Name.empty())
    return;
  Out += Name;
  Out += "::";
}

/// 展開した関数のデマングルした名前。
static std::string subprogramName(const DISubprogram *SP) {
  if (!SP)
    return std::string();
  if (StringRef Linkage = SP->getLinkageName(); !Linkage.empty())
    return demangle(Linkage);
  std::string Out;
  appendScope(SP->getScope(), Out);
  Out += SP->getName();
  return Out;
}

void NOSDebug::beginModule(Module *M) {
  for (const DICompileUnit *CU : M->debug_compile_units())
    if (CU->getEmissionKind() != DICompileUnit::NoDebug)
      Active = true;
}

void NOSDebug::beginFunction(const MachineFunction *MF) {
  Name.clear();
  if (!Active || !MF->getFunction().getSubprogram())
    return;
  Name = demangle(Asm.CurrentFnSym->getName());
}

void NOSDebug::beginBasicBlockSection(const MachineBasicBlock &MBB) {
  if (Name.empty())
    return;
  // 基本ブロックの区画は別の塊になるので、区画ごとに一つの関数の項にする。
  Begin = MBB.isEntryBlock() ? Asm.CurrentFnSym : MBB.getSymbol();
  Previous = nullptr;
}

void NOSDebug::endBasicBlockSection(const MachineBasicBlock &MBB) {
  if (!Begin)
    return;
  MCSymbol *End = Asm.createTempSymbol("nos_debug_end");
  Asm.OutStreamer->emitLabel(End);
  Asm.OutStreamer->emitNOSDebugFunction(Begin, End, Name);
  Begin = nullptr;
}

uint64_t NOSDebug::inlineIndex(const DILocation *At,
                               const DISubprogram *Callee) {
  if (!At)
    return NOS_NO_INDEX;
  if (auto It = Inlines.find(At); It != Inlines.end())
    return It->second;
  // 外側の展開を先に作る：外側の展開した関数は、この展開した場所を持つ関数。
  uint64_t Parent =
      inlineIndex(At->getInlinedAt(), At->getScope()->getSubprogram());
  uint64_t Index = Inlines.size();
  Asm.OutStreamer->emitNOSDebugInline(Index, subprogramName(Callee),
                                      filePath(At->getFile()), At->getLine(),
                                      At->getColumn(), Parent);
  Inlines[At] = Index;
  return Index;
}

void NOSDebug::beginInstruction(const MachineInstr *MI) {
  if (!Begin || MI->isMetaInstruction())
    return;
  const DILocation *Loc = MI->getDebugLoc().get();
  if (!Loc || Loc == Previous)
    return;
  Previous = Loc;
  uint64_t Inlined =
      inlineIndex(Loc->getInlinedAt(), Loc->getScope()->getSubprogram());
  MCSymbol *Label = Asm.createTempSymbol("nos_debug_line");
  Asm.OutStreamer->emitLabel(Label);
  Asm.OutStreamer->emitNOSDebugLine(Begin, Label, filePath(Loc->getFile()),
                                    Loc->getLine(), Loc->getColumn(), Inlined);
}
