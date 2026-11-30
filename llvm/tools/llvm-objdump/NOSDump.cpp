//===-- NOSDump.cpp - .NOS-specific dumper --------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "NOSDump.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/Object/NOS.h"
#include "llvm/Support/Casting.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/raw_ostream.h"
#include <cstdint>

using namespace llvm;
using namespace llvm::object;

Error objdump::getNOSRelocationValueString(const NOSObjectFileBase *Obj,
                                           const RelocationRef &Rel,
                                           SmallVectorImpl<char> &Result) {
  raw_svector_ostream OS(Result);
  uint64_t Type = Rel.getType();
  int64_t Addend = Obj->getRelocationAddend(Rel.getRawDataRefImpl());

  if (Type == NOS_RELOC_THREAD_INDEX_RELATIVE32) {
    OS << "<thread_index>";
  } else {
    symbol_iterator Sym = Rel.getSymbol();
    if (Sym == Obj->symbol_end()) {
      OS << "<no-symbol>";
    } else {
      Expected<StringRef> NameOrErr = Sym->getName();
      if (!NameOrErr)
        return NameOrErr.takeError();
      if (NameOrErr->empty())
        OS << "<anonymous>";
      else
        OS << *NameOrErr;
    }
  }

  if (Addend != 0) {
    uint64_t Mag = Addend < 0 ? (0ULL - static_cast<uint64_t>(Addend))
                              : static_cast<uint64_t>(Addend);
    OS << (Addend < 0 ? "-0x" : "+0x") << utohexstr(Mag, /*LowerCase=*/true);
  }
  return Error::success();
}

static const char *getNOSUnwindClauseKindName(uint64_t Kind) {
  switch (Kind) {
  case NOS_UNWIND_CLAUSE_CLEANUP:
    return "cleanup";
  case NOS_UNWIND_CLAUSE_CATCH_ALL:
    return "catch-all";
  case NOS_UNWIND_CLAUSE_CATCH:
    return "catch";
  default:
    return "unknown";
  }
}

static void printNOSUnwindScope(raw_ostream &OS, const NOSImageFile &Img,
                                uint64_t ScopeOffset) {
  Expected<ArrayRef<uint8_t>> ScopeBytes =
      Img.getImageBytes(ScopeOffset, sizeof(nos_unwind_scope));
  if (!ScopeBytes) {
    OS << "    scope: <invalid offset " << format_hex(ScopeOffset, 18) << ": "
       << toString(ScopeBytes.takeError()) << ">\n";
    return;
  }

  nos_unwind_scope Scope =
      readNOSStruct<nos_unwind_scope>(ScopeBytes->data());
  OS << "    scope @ " << format_hex(ScopeOffset, 18)
     << ": matcher=" << format_hex(Scope.matcher, 18)
     << " sites=" << Scope.site_count << " clauses=" << Scope.clause_count
     << '\n';

  if (Scope.site_count > 0) {
    if (Scope.site_count > UINT64_MAX / sizeof(nos_unwind_site)) {
      OS << "      sites: <count overflow>\n";
    } else {
      Expected<ArrayRef<uint8_t>> SitesBytes = Img.getImageBytes(
          Scope.sites, Scope.site_count * sizeof(nos_unwind_site));
      if (!SitesBytes) {
        OS << "      sites: <invalid: " << toString(SitesBytes.takeError())
           << ">\n";
      } else {
        for (uint64_t I = 0; I < Scope.site_count; ++I) {
          nos_unwind_site S = readNOSStruct<nos_unwind_site>(
              SitesBytes->data() + I * sizeof(nos_unwind_site));
          OS << "      site[" << I << "]: [" << format_hex(S.start, 18) << ", "
             << format_hex(S.start + S.length, 18)
             << ") landing=" << format_hex(S.landing, 18)
             << " clauses=[" << S.clause_first << ".."
             << (S.clause_first + S.clause_count) << ")\n";
        }
      }
    }
  }

  if (Scope.clause_count > 0) {
    if (Scope.clause_count > UINT64_MAX / sizeof(nos_unwind_clause)) {
      OS << "      clauses: <count overflow>\n";
    } else {
      Expected<ArrayRef<uint8_t>> ClausesBytes = Img.getImageBytes(
          Scope.clauses, Scope.clause_count * sizeof(nos_unwind_clause));
      if (!ClausesBytes) {
        OS << "      clauses: <invalid: " << toString(ClausesBytes.takeError())
           << ">\n";
      } else {
        for (uint64_t I = 0; I < Scope.clause_count; ++I) {
          nos_unwind_clause C = readNOSStruct<nos_unwind_clause>(
              ClausesBytes->data() + I * sizeof(nos_unwind_clause));
          OS << "      clause[" << I
             << "]: kind=" << getNOSUnwindClauseKindName(C.kind)
             << " selector=" << C.selector;
          if (C.kind == NOS_UNWIND_CLAUSE_CATCH)
            OS << " type=" << format_hex(C.type_offset, 18);
          OS << '\n';
        }
      }
    }
  }
}

void objdump::printNOSUnwindInfo(const NOSObjectFileBase *Obj) {
  static constexpr const char *SavedRegNames[NOS_UNWIND_SAVED] = {
      "rbx", "rbp", "r12", "r13", "r14", "r15",
  };

  Expected<std::vector<nos_obj_unwind>> TableOrErr = Obj->getUnwindTable();
  if (!TableOrErr) {
    outs() << "error reading .NOS unwind table: "
           << toString(TableOrErr.takeError()) << '\n';
    return;
  }

  raw_ostream &OS = outs();
  const auto &Table = *TableOrErr;
  if (Table.empty()) {
    OS << "No .NOS unwind records.\n";
    return;
  }

  const auto *Img = dyn_cast<NOSImageFile>(Obj);
  if (Img) {
    OS << "NOS Unwind Table (" << Table.size()
       << " entries, 32 bytes each; " << Img->getUnwindDescs().size()
       << " frame descriptors, 56 bytes each):\n";
  } else {
    OS << "NOS Unwind Table (" << Table.size()
       << " object entries, 80 bytes each):\n";
  }

  for (size_t I = 0; I < Table.size(); ++I) {
    const nos_obj_unwind &U = Table[I];
    const char *BaseReg = (U.frame & NOS_UNWIND_FRAME_RBP) ? "rbp" : "rsp";
    uint64_t FrameOff = U.frame & NOS_UNWIND_FRAME_OFFSET;

    OS << "  [" << I << "] range=[" << format_hex(U.start, 18) << ", "
       << format_hex(U.start + U.length, 18) << ") len=" << U.length
       << " frame=" << BaseReg << "+" << format_hex(FrameOff, 1);

    bool AnySaved = false;
    for (unsigned R = 0; R < NOS_UNWIND_SAVED; ++R) {
      if (U.saved[R] == 0)
        continue;
      if (!AnySaved) {
        OS << " saved={";
        AnySaved = true;
      } else {
        OS << ", ";
      }
      OS << SavedRegNames[R] << "=[F-" << (U.saved[R] * 8) << "]";
    }
    if (AnySaved)
      OS << '}';
    OS << '\n';

    if (U.scope != 0) {
      if (Img)
        printNOSUnwindScope(OS, *Img, U.scope);
      else
        OS << "    scope: " << format_hex(U.scope, 18) << '\n';
    }
  }
}
