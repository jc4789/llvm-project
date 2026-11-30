//===- llvm/MC/MCSymbolNOS.h - .NOS Machine Code Symbols --------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_MC_MCSYMBOLNOS_H
#define LLVM_MC_MCSYMBOLNOS_H

#include "llvm/ADT/StringRef.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/MC/MCSymbol.h"
#include "llvm/MC/MCSymbolTableEntry.h"
#include <cstdint>

namespace llvm {

class MCExpr;

/// Symbol representation for Nocturne .NOBJ files (docs/nos.md §5.2, §5.3).
/// Must remain trivially destructible (allocated in MCContext BumpPtrAllocator).
class MCSymbolNOS : public MCSymbol {
  mutable uint64_t Scope = NOS_SCOPE_LOCAL;
  mutable uint64_t NOSFlags = 0; // bitmask of NOS_SYM_*
  uint64_t Size = 0;
  const MCExpr *SizeExpr = nullptr;
  const char *ImportLib = nullptr;
  uint64_t ImportLibBytes = 0;
  uint64_t ImportFlags = 0; // bitmask of NOS_IMPORT_*
  const char *Shape = nullptr;
  uint64_t ShapeBytes = 0;
  mutable bool ScopeSet = false;
  mutable bool SectionSym = false;

public:
  MCSymbolNOS(const MCSymbolTableEntry *Name, bool IsTemporary)
      : MCSymbol(Name, IsTemporary) {}

  uint64_t getScope() const { return Scope; }
  void setScope(uint64_t S) const {
    Scope = S;
    ScopeSet = true;
  }
  bool isScopeSet() const { return ScopeSet; }

  uint64_t getNOSFlags() const { return NOSFlags; }
  void setNOSFlags(uint64_t F) const { NOSFlags = F; }
  void addNOSFlags(uint64_t F) const { NOSFlags |= F; }
  bool hasNOSFlag(uint64_t F) const { return (NOSFlags & F) != 0; }

  bool isExport() const { return hasNOSFlag(NOS_SYM_EXPORT); }
  void setExport() const {
    addNOSFlags(NOS_SYM_EXPORT);
    setScope(NOS_SCOPE_IMAGE);
  }

  bool isImport() const { return hasNOSFlag(NOS_SYM_IMPORT); }

  bool isRepeatable() const { return hasNOSFlag(NOS_SYM_REPEATABLE); }
  void setRepeatable() const { addNOSFlags(NOS_SYM_REPEATABLE); }

  bool isFunction() const { return hasNOSFlag(NOS_SYM_FUNCTION); }
  void setFunction() const { addNOSFlags(NOS_SYM_FUNCTION); }

  bool isThread() const { return hasNOSFlag(NOS_SYM_THREAD); }
  void setThread() const { addNOSFlags(NOS_SYM_THREAD); }

  bool isSectionSym() const { return SectionSym; }
  void setSectionSym(bool V = true) const { SectionSym = V; }

  uint64_t getSize() const { return Size; }
  void setSize(uint64_t S) { Size = S; }

  const MCExpr *getSizeExpr() const { return SizeExpr; }
  void setSizeExpr(const MCExpr *E) { SizeExpr = E; }

  /// Record import metadata. \p PersistentLib must outlive MCContext
  /// (e.g. copied into MCContext::allocate()).
  void setImport(StringRef PersistentLib, uint64_t Flags = 0) {
    ImportLib = PersistentLib.data();
    ImportLibBytes = PersistentLib.size();
    ImportFlags = Flags;
    NOSFlags |= NOS_SYM_IMPORT;
    setScope(NOS_SCOPE_IMAGE);
  }

  StringRef getImportLibrary() const {
    return ImportLib ? StringRef(ImportLib, ImportLibBytes) : StringRef();
  }
  uint64_t getImportFlags() const { return ImportFlags; }

  /// Record calling-shape seal bytes (docs/nos.md §3.5, §5.2).
  /// \p PersistentShape must outlive MCContext (e.g. copied into
  /// MCContext::allocate()).
  void setShape(StringRef PersistentShape) {
    Shape = PersistentShape.empty() ? nullptr : PersistentShape.data();
    ShapeBytes = PersistentShape.size();
  }

  StringRef getShape() const {
    return Shape ? StringRef(Shape, ShapeBytes) : StringRef();
  }
};

} // end namespace llvm

#endif // LLVM_MC_MCSYMBOLNOS_H
