//===- Nocturne/DynamicLibrary.inc - Nocturne DynamicLibrary ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// A Nocturne program is linked whole: there are no libraries to load into a
// running app, and its own symbols are not looked up by name. Only symbols
// added with DynamicLibrary::AddSymbol and the C streams below are found.
//
//===----------------------------------------------------------------------===//

#include <cstdio>
#include <cstring>

DynamicLibrary::HandleSet::~HandleSet() {
  // llvm_shutdown called, Return to default
  DynamicLibrary::SearchOrder = DynamicLibrary::SO_Linker;
}

void *DynamicLibrary::HandleSet::DLOpen(const char *File, std::string *Err) {
  // The program itself (File is null) opens, as the set of handles like on
  // Windows: the JIT asks for it before it looks a symbol up. Its own symbols
  // are found only when they were added.
  if (!File)
    return &getGlobals().OpenedHandles;
  if (Err)
    *Err = "Nocturne loads no libraries into a running app";
  return &Invalid;
}

void DynamicLibrary::HandleSet::DLClose(void *Handle) {}

static void *DoSearch(const char *SymbolName) {
  if (!strcmp(SymbolName, "stdin"))
    return &stdin;
  if (!strcmp(SymbolName, "stdout"))
    return &stdout;
  if (!strcmp(SymbolName, "stderr"))
    return &stderr;
  return nullptr;
}

void *DynamicLibrary::HandleSet::DLSym(void *Handle, const char *Symbol) {
  // プログラムのハンドルは、プログラムが足した記号を返す。ORC はプログラムの
  // 記号をこのハンドルで探す（MCJIT の SearchForAddressOfSymbol は、同じ記号を
  // 先に自分で見る）。
  Globals &G = getGlobals();
  if (Handle != &G.OpenedHandles)
    return nullptr;
  SmartScopedLock<true> Lock(G.SymbolsMutex);
  auto I = G.ExplicitSymbols.find(Symbol);
  return I == G.ExplicitSymbols.end() ? DoSearch(Symbol) : I->second;
}
