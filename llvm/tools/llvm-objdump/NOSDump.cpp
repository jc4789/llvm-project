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

  if (Type == NOS_RELOC_HEADER64) {
    OS << "<image_header>";
  } else if (Type == NOS_RELOC_THREAD_INDEX_RELATIVE32) {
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

static void printNOSUnwindLanguage(raw_ostream &OS, const NOSImageFile &Img,
                                   uint64_t LangOffset) {
  Expected<ArrayRef<uint8_t>> LangBytes =
      Img.getImageBytes(LangOffset, sizeof(nos_unwind_language));
  if (!LangBytes) {
    OS << "    language: <invalid offset " << format_hex(LangOffset, 18)
       << ": " << toString(LangBytes.takeError()) << ">\n";
    return;
  }

  nos_unwind_language Lang = readNOSStruct<nos_unwind_language>(LangBytes->data());
  OS << "    language @ " << format_hex(LangOffset, 18)
     << ": handler=" << format_hex(Lang.handler, 18)
     << " sites=" << Lang.site_count << " actions=" << Lang.action_count
     << " types=" << Lang.type_count << '\n';

  if (Lang.site_count > 0) {
    if (Lang.site_count > UINT64_MAX / sizeof(nos_unwind_site)) {
      OS << "      sites: <count overflow>\n";
    } else {
      Expected<ArrayRef<uint8_t>> SitesBytes = Img.getImageBytes(
          Lang.sites, Lang.site_count * sizeof(nos_unwind_site));
      if (!SitesBytes) {
        OS << "      sites: <invalid: " << toString(SitesBytes.takeError())
           << ">\n";
      } else {
        for (uint64_t I = 0; I < Lang.site_count; ++I) {
          nos_unwind_site S = readNOSStruct<nos_unwind_site>(
              SitesBytes->data() + I * sizeof(nos_unwind_site));
          OS << "      site[" << I << "]: [" << format_hex(S.start, 18) << ", "
             << format_hex(S.start + S.length, 18)
             << ") landing=" << format_hex(S.landing, 18)
             << " action=" << S.action << '\n';
        }
      }
    }
  }

  if (Lang.action_count > 0) {
    if (Lang.action_count > UINT64_MAX / sizeof(nos_unwind_action)) {
      OS << "      actions: <count overflow>\n";
    } else {
      Expected<ArrayRef<uint8_t>> ActionsBytes = Img.getImageBytes(
          Lang.actions, Lang.action_count * sizeof(nos_unwind_action));
      if (!ActionsBytes) {
        OS << "      actions: <invalid: " << toString(ActionsBytes.takeError())
           << ">\n";
      } else {
        for (uint64_t I = 0; I < Lang.action_count; ++I) {
          nos_unwind_action A = readNOSStruct<nos_unwind_action>(
              ActionsBytes->data() + I * sizeof(nos_unwind_action));
          OS << "      action[" << I << "]: type=" << A.type
             << (A.type == 0 ? " (cleanup)" : "") << " next=" << A.next << '\n';
        }
      }
    }
  }

  if (Lang.type_count > 0) {
    if (Lang.type_count > UINT64_MAX / sizeof(uint64_t)) {
      OS << "      types: <count overflow>\n";
    } else {
      Expected<ArrayRef<uint8_t>> TypesBytes =
          Img.getImageBytes(Lang.types, Lang.type_count * sizeof(uint64_t));
      if (!TypesBytes) {
        OS << "      types: <invalid: " << toString(TypesBytes.takeError())
           << ">\n";
      } else {
        for (uint64_t I = 0; I < Lang.type_count; ++I) {
          uint64_t TypeSlot =
              support::endian::read64le(TypesBytes->data() + I * sizeof(uint64_t));
          OS << "      type[" << I << "]: ";
          if (TypeSlot == 0)
            OS << "<catch-all>\n";
          else
            OS << format_hex(TypeSlot, 18) << '\n';
        }
      }
    }
  }
}

void objdump::printNOSUnwindInfo(const NOSObjectFileBase *Obj) {
  static constexpr const char *SavedRegNames[NOS_UNWIND_SAVED] = {
      "rbx", "rbp", "r12", "r13", "r14", "r15",
  };

  Expected<std::vector<nos_unwind>> TableOrErr = Obj->getUnwindTable();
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
  OS << "NOS Unwind Table (" << Table.size() << " entries, 80 bytes each):\n";
  for (size_t I = 0; I < Table.size(); ++I) {
    const nos_unwind &U = Table[I];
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

    if (U.language != 0) {
      if (Img)
        printNOSUnwindLanguage(OS, *Img, U.language);
      else
        OS << "    language: " << format_hex(U.language, 18) << '\n';
    }
  }
}
