//===- NOSMetadata.cpp - NOS の名前の印 ----------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "NOSMetadata.h"
#include "common/nos.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/CodeGen/AsmPrinter.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/Metadata.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/NOSAttributes.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/Support/Endian.h"

using namespace llvm;

void NOSMetadata::endFunction(const MachineFunction *MF) {
  for (const auto &[Name, Shape] : MF->getExternalCalls()) {
    auto It = ExternalCalls.find(Name);
    if (It == ExternalCalls.end())
      ExternalCalls.insert({Names.save(Name), Shape});
    else if (It->second != Shape)
      It->second.clear();
  }
}

/// 関数 F の呼び出しの形の印の bytes。言語の前の段が付けた印か、IR の型から
/// 作る。作れなければ空（形を書けない宣言：docs/nos.md の 5.2）。
static std::string functionShape(const Function &F) {
  if (std::optional<StringRef> Hex = nos::getAttribute(F, nos::ShapeAttr)) {
    std::string Bytes;
    if (tryGetFromHex(*Hex, Bytes))
      return Bytes;
    return std::string();
  }
  return nos::encodeShape(F).value_or(std::string());
}

static std::string dataShape() {
  std::string Bytes(8, '\0');
  support::endian::write64le(Bytes.data(), NOS_SHAPE_DATA);
  return Bytes;
}

/// GV の名前の形の印の bytes。
static std::string shapeOf(const GlobalValue &GV) {
  const GlobalObject *Object = GV.getAliaseeObject();
  if (const auto *F = dyn_cast_or_null<Function>(Object))
    return functionShape(*F);
  if (isa_and_nonnull<GlobalVariable>(Object))
    return dataShape();
  return std::string();
}

void NOSMetadata::endModule() {
  MCStreamer &OS = *Asm.OutStreamer;
  std::optional<StringRef> LibcallLibrary = nos::getLibcallLibrary(*M);

  for (const GlobalValue &GV : M->global_values()) {
    if (GV.hasPrivateLinkage() || GV.hasAppendingLinkage() ||
        GV.getName().starts_with("llvm."))
      continue;
    if (const auto *F = dyn_cast<Function>(&GV); F && F->isIntrinsic())
      continue;
    bool Forward = nos::isForward(GV);
    // 使わない宣言は名前にしない。コンパイラーが作る呼び出しの相手は使う宣言。
    if (GV.isDeclarationForLinker() && !Forward && GV.use_empty() &&
        !ExternalCalls.count(GV.getName()))
      continue;

    // 形は名前で結ぶ物の印で、局所の名前は持たない。
    MCSymbol *Symbol = Asm.getSymbol(&GV);
    const auto *Object = dyn_cast<GlobalObject>(&GV);
    if (!GV.hasLocalLinkage()) {
      if (std::string Shape = shapeOf(GV); !Shape.empty())
        OS.emitNOSShape(Symbol, Shape);
      if (Object)
        if (std::optional<StringRef> Name =
                nos::getAttribute(*Object, nos::NameAttr))
          OS.emitNOSName(Symbol, *Name);
    }

    // 定義の無い名前の旗 FUNCTION と THREAD（docs/nos.md の 5.2）。定義の
    // ある名前の旗は、定義の塊の種類で決まる。
    if (GV.isDeclarationForLinker()) {
      if (isa_and_nonnull<Function>(GV.getAliaseeObject()))
        OS.emitSymbolAttribute(Symbol, MCSA_ELF_TypeFunction);
      else if (GV.isThreadLocal())
        OS.emitSymbolAttribute(Symbol, MCSA_ELF_TypeTLS);
    }
    if (Forward) {
      OS.emitNOSForward(Symbol, *nos::getAttribute(*Object, nos::ImportAttr));
      continue;
    }
    if (std::optional<StringRef> Library = nos::getImportLibrary(GV)) {
      OS.emitNOSImport(Symbol, *Library,
                       nos::getAttribute(*Object, nos::OptionalAttr)
                           .has_value());
      continue;
    }
    if (GV.isDeclarationForLinker())
      continue;

    if (GV.hasDLLExportStorageClass())
      OS.emitNOSExport(Symbol, Object && nos::getAttribute(*Object,
                                                           nos::GateAttr));
    if (!GV.hasLocalLinkage() && (GV.isWeakForLinker() || GV.hasComdat()))
      OS.emitNOSRepeatable(Symbol);
    if (!Object)
      continue;
    if (std::optional<StringRef> Features =
            nos::getAttribute(*Object, nos::AssumesAttr))
      OS.emitNOSAssumes(Symbol, *Features);
  }

  if (const NamedMDNode *Paths = M->getNamedMetadata(nos::PathsMetadata)) {
    // 道は、基の関数を定義するモジュールが書く。リンクの時の最適化では、ほかの
    // モジュールから取り込んだ関数（定義を持たない基）の項と、REPEATABLE の基の
    // 同じ条件の項が、モジュールに入る（docs/nos.md の 5.7）。
    SmallDenseSet<std::pair<const Function *, const MDString *>, 8> Written;
    for (const MDNode *Entry : Paths->operands()) {
      const auto *Base =
          Entry->getNumOperands() == 3
              ? mdconst::dyn_extract_or_null<Function>(Entry->getOperand(0))
              : nullptr;
      if (Base && Base->isDeclarationForLinker())
        continue;
      const auto *Path =
          Base ? mdconst::dyn_extract_or_null<Function>(Entry->getOperand(1))
               : nullptr;
      const auto *Condition =
          Path ? dyn_cast<MDString>(Entry->getOperand(2)) : nullptr;
      if (!Condition) {
        Asm.OutContext.reportError(
            SMLoc(), "malformed '" + nos::PathsMetadata + "' entry");
        continue;
      }
      if (!Written.insert({Base, Condition}).second)
        continue;
      OS.emitNOSPath(Asm.getSymbol(Base), Asm.getSymbol(Path),
                     Condition->getString());
    }
  }

  // IR に宣言の無い、コンパイラーが作る呼び出しの相手（libcall、および
  // intrinsic から下がった宣言済みのインポート関数）。
  StringMap<std::pair<StringRef, bool>> DeclaredImports;
  if (const NamedMDNode *DI =
          M->getNamedMetadata(nos::DeclaredImportsMetadata)) {
    for (const MDNode *Entry : DI->operands()) {
      if (Entry->getNumOperands() < 2)
        continue;
      const auto *SymName = dyn_cast<MDString>(Entry->getOperand(0));
      const auto *LibName = dyn_cast<MDString>(Entry->getOperand(1));
      if (!SymName || !LibName)
        continue;
      bool Optional = Entry->getNumOperands() >= 3;
      DeclaredImports.try_emplace(SymName->getString(), LibName->getString(),
                                  Optional);
    }
  }
  for (const auto &[Name, Shape] : ExternalCalls) {
    if (M->getNamedValue(Name))
      continue;
    MCSymbol *Symbol = Asm.GetExternalSymbolSymbol(Name);
    OS.emitSymbolAttribute(Symbol, MCSA_ELF_TypeFunction);
    if (!Shape.empty())
      OS.emitNOSShape(Symbol, Shape);
    if (auto It = DeclaredImports.find(Name); It != DeclaredImports.end())
      OS.emitNOSImport(Symbol, It->second.first, It->second.second);
    else if (LibcallLibrary)
      OS.emitNOSImport(Symbol, *LibcallLibrary, /*Optional=*/false);
  }
}
