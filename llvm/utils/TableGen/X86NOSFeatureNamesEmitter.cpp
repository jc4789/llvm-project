//===- X86NOSFeatureNamesEmitter.cpp - 命令が要る CPU の機能の名前 --------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// X86 の命令ごとに、その命令が要る CPU の機能の名前の組を引く表を出す（.NOS の
// docs/nos.md の 3.11 と 5.1）。名前は X86InstrFeatureNames.td にあり、
// 述語ごとの名前（X86NOSPredicateNames）、機能の述語の組ごとの名前
// （X86NOSPredicateSetNames）、命令の名前の正規表現ごとの名前
// （X86NOSInstrNames）から組を作る。符号化できる命令は全部、述語か正規表現の
// どちらかで名前を決めるか、名前を決められない命令として宣言されていなければ
// ならず、そうでない命令があれば誤りにする。
//
//===----------------------------------------------------------------------===//

#include "Common/CodeGenInstruction.h"
#include "Common/CodeGenTarget.h"
#include "Common/Types.h"
#include "X86RecognizableInstr.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/Support/Regex.h"
#include "llvm/TableGen/CodeGenHelpers.h"
#include "llvm/TableGen/Error.h"
#include "llvm/TableGen/Record.h"
#include "llvm/TableGen/TableGenBackend.h"
#include <map>
#include <optional>

using namespace llvm;

namespace {

// 命令の名前の正規表現の組と、合う命令に与える名前。
struct InstrEntry {
  const Record *Def;
  std::vector<std::pair<std::string, Regex>> Patterns;
  std::vector<unsigned> Names;
  bool IgnorePredicates;
  bool Known;
  std::vector<bool> PatternUsed;
};

// 機能の述語の組と、その組をちょうど持つ命令に、述語ごとの名前の和の代わりに
// 与える名前。
struct PredicateSetEntry {
  const Record *Def;
  std::vector<const Record *> Preds;
  std::vector<unsigned> Names;
  bool Used = false;
};

class X86NOSFeatureNamesEmitter {
  const RecordKeeper &Records;
  const CodeGenTarget Target;

  // 名前の表。添字は名前の byte の昇順の位置ではなく、出てきた順の番号で、
  // 出す時に並べ替える。
  StringMap<unsigned> NameIndex;
  std::vector<StringRef> Names;

  DenseMap<const Record *, std::vector<unsigned>> PredicateNames;
  std::vector<PredicateSetEntry> PredicateSets;
  std::vector<InstrEntry> Entries;

  unsigned internName(const Record *Def, StringRef Name);
  std::vector<unsigned> readNames(const Record *Def);
  void readPredicates();
  void readPredicateSets();
  void readEntries();
  // 命令の名前の組。名前を決められないと宣言された命令は std::nullopt。
  std::optional<std::vector<unsigned>> classify(const CodeGenInstruction &Inst);

public:
  X86NOSFeatureNamesEmitter(const RecordKeeper &R) : Records(R), Target(R) {}
  void run(raw_ostream &OS);
};

} // namespace

// docs/nos.md の 3.11：名前は空でなく、空白、制御文字、`,`、`:` を含まない。
// 作り手の CPUID の欄の名前を小文字にした物なので、ASCII の大文字も含まない。
unsigned X86NOSFeatureNamesEmitter::internName(const Record *Def,
                                               StringRef Name) {
  if (Name.empty())
    PrintFatalError(Def->getLoc(), "機能の名前が空である");
  for (char C : Name) {
    unsigned char U = C;
    if (U <= 0x20 || U >= 0x7f || C == ',' || C == ':' ||
        (C >= 'A' && C <= 'Z'))
      PrintFatalError(
          Def->getLoc(),
          "機能の名前 '" + Name +
              "' は、作り手の CPUID の欄の名前を小文字にした物でない");
  }
  auto [It, Inserted] = NameIndex.try_emplace(Name, Names.size());
  if (Inserted)
    Names.push_back(It->getKey());
  return It->second;
}

std::vector<unsigned> X86NOSFeatureNamesEmitter::readNames(const Record *Def) {
  std::vector<unsigned> Result;
  for (StringRef Name : Def->getValueAsListOfStrings("Names")) {
    unsigned I = internName(Def, Name);
    if (is_contained(Result, I))
      PrintFatalError(Def->getLoc(), "機能の名前 '" + Name + "' が二度ある");
    Result.push_back(I);
  }
  return Result;
}

void X86NOSFeatureNamesEmitter::readPredicates() {
  for (const Record *Def :
       Records.getAllDerivedDefinitions("X86NOSPredicateNames")) {
    const Record *Pred = Def->getValueAsDef("Pred");
    if (!PredicateNames.try_emplace(Pred, readNames(Def)).second)
      PrintFatalError(Def->getLoc(), "述語 " + Pred->getName() +
                                         " の名前が二度宣言されている");
  }
}

void X86NOSFeatureNamesEmitter::readPredicateSets() {
  for (const Record *Def :
       Records.getAllDerivedDefinitions("X86NOSPredicateSetNames")) {
    PredicateSetEntry E{Def, Def->getValueAsListOfDefs("Preds"),
                        readNames(Def)};
    if (E.Preds.empty())
      PrintFatalError(Def->getLoc(), "述語の組が空である");
    for (const Record *Pred : E.Preds) {
      auto It = PredicateNames.find(Pred);
      if (It == PredicateNames.end() || It->second.empty())
        PrintFatalError(Def->getLoc(),
                        "述語 " + Pred->getName() + " は機能の名前を持たない");
    }
    sort(E.Preds);
    if (adjacent_find(E.Preds) != E.Preds.end())
      PrintFatalError(Def->getLoc(), "述語の組に同じ述語が二度ある");
    for (const PredicateSetEntry &Other : PredicateSets)
      if (Other.Preds == E.Preds)
        PrintFatalError(Def->getLoc(),
                        "同じ述語の組の名前が二度宣言されている");
    PredicateSets.push_back(std::move(E));
  }
}

void X86NOSFeatureNamesEmitter::readEntries() {
  for (const Record *Def :
       Records.getAllDerivedDefinitions("X86NOSInstrNames")) {
    InstrEntry E{Def,
                 {},
                 readNames(Def),
                 Def->getValueAsBit("IgnorePredicates"),
                 Def->getValueAsBit("Known"),
                 {}};
    if (!E.Known && !E.Names.empty())
      PrintFatalError(Def->getLoc(),
                      "名前を決められない命令の宣言が、名前を持っている");
    for (StringRef P : Def->getValueAsListOfStrings("Patterns")) {
      Regex R(("^(" + P + ")$").str());
      std::string Err;
      if (!R.isValid(Err))
        PrintFatalError(Def->getLoc(),
                        "正規表現 '" + P + "' が正しくない：" + Err);
      E.Patterns.emplace_back(P.str(), std::move(R));
    }
    if (E.Patterns.empty())
      PrintFatalError(Def->getLoc(), "命令の正規表現が無い");
    E.PatternUsed.assign(E.Patterns.size(), false);
    Entries.push_back(std::move(E));
  }
}

std::optional<std::vector<unsigned>>
X86NOSFeatureNamesEmitter::classify(const CodeGenInstruction &Inst) {
  const Record *Def = Inst.TheDef;
  StringRef InstName = Def->getName();

  std::vector<InstrEntry *> Additive, Exclusive;
  for (InstrEntry &E : Entries) {
    bool Matched = false;
    for (auto [I, P] : enumerate(E.Patterns))
      if (P.second.match(InstName)) {
        E.PatternUsed[I] = true;
        Matched = true;
      }
    if (!Matched)
      continue;
    if (E.IgnorePredicates || !E.Known)
      Exclusive.push_back(&E);
    else
      Additive.push_back(&E);
  }

  if (!Exclusive.empty()) {
    if (Exclusive.size() + Additive.size() != 1)
      PrintFatalError(Def->getLoc(),
                      "命令 " + InstName +
                          " に、述語を使わない宣言とほかの宣言が共に合う：" +
                          Exclusive.front()->Def->getName());
    if (!Exclusive.front()->Known)
      return std::nullopt;
    return Exclusive.front()->Names;
  }

  std::vector<unsigned> Result;
  auto Add = [&](ArrayRef<unsigned> Ns) {
    for (unsigned N : Ns)
      if (!is_contained(Result, N))
        Result.push_back(N);
  };
  std::vector<const Record *> Features;
  for (const Record *Pred : Def->getValueAsListOfDefs("Predicates")) {
    auto It = PredicateNames.find(Pred);
    if (It == PredicateNames.end())
      PrintFatalError(Def->getLoc(),
                      "命令 " + InstName + " の述語 " + Pred->getName() +
                          " が要る機能の名前が X86InstrFeatureNames.td に無い");
    if (It->second.empty())
      continue;
    Features.push_back(Pred);
    Add(It->second);
  }
  sort(Features);
  Features.erase(llvm::unique(Features), Features.end());
  for (PredicateSetEntry &S : PredicateSets)
    if (S.Preds == Features) {
      Result.clear();
      Add(S.Names);
      S.Used = true;
      break;
    }
  for (InstrEntry *E : Additive)
    Add(E->Names);
  bool Classified = !Features.empty() || !Additive.empty();

  if (!Classified)
    PrintFatalError(
        Def->getLoc(),
        "命令 " + InstName +
            " が要る機能の名前を決められない（X86InstrFeatureNames.td "
            "に宣言が無い）");
  return Result;
}

void X86NOSFeatureNamesEmitter::run(raw_ostream &OS) {
  emitSourceFileHeader("X86 の命令が要る CPU の機能の名前", OS);
  readPredicates();
  readPredicateSets();
  readEntries();

  // 名前を決められない命令の組の番号は、組の数（どの組の番号とも重ならない）。
  ArrayRef<const CodeGenInstruction *> Insts = Target.getInstructions();
  std::vector<std::optional<std::vector<unsigned>>> InstSets(Insts.size());
  for (auto [I, Inst] : enumerate(Insts)) {
    const Record *Def = Inst->TheDef;
    if (!Def->isSubClassOf("X86Inst")) {
      InstSets[I] = std::vector<unsigned>();
      continue;
    }
    X86Disassembler::RecognizableInstrBase RI(*Inst);
    if (RI.Form == X86Local::Pseudo) {
      // 符号化を持たない命令は、オブジェクトに出ない。
      InstSets[I] = std::vector<unsigned>();
      continue;
    }
    InstSets[I] = classify(*Inst);
  }

  for (const PredicateSetEntry &S : PredicateSets)
    if (!S.Used)
      PrintFatalError(S.Def->getLoc(), "この述語の組をちょうど持つ命令が無い");
  for (const InstrEntry &E : Entries)
    for (auto [I, P] : enumerate(E.Patterns))
      if (!E.PatternUsed[I])
        PrintFatalError(E.Def->getLoc(),
                        "正規表現 '" + P.first + "' に合う命令が無い");

  // 名前を byte の昇順に並べ、組の中も同じ順にする。
  std::vector<unsigned> Order(Names.size());
  for (unsigned I = 0; I != Names.size(); ++I)
    Order[I] = I;
  sort(Order, [&](unsigned A, unsigned B) { return Names[A] < Names[B]; });
  std::vector<unsigned> Rank(Names.size());
  for (auto [R, I] : enumerate(Order))
    Rank[I] = R;

  std::map<std::vector<unsigned>, unsigned> SetIndex;
  std::vector<const std::vector<unsigned> *> Sets;
  std::vector<unsigned> InstSet(Insts.size());
  std::vector<std::vector<unsigned>> Ranked(Insts.size());
  for (auto [I, S] : enumerate(InstSets)) {
    if (!S)
      continue;
    std::vector<unsigned> &R = Ranked[I];
    for (unsigned N : *S)
      R.push_back(Rank[N]);
    sort(R);
    auto [It, Inserted] = SetIndex.try_emplace(R, Sets.size());
    if (Inserted)
      Sets.push_back(&It->first);
    InstSet[I] = It->second;
  }
  unsigned UnnamedSet = Sets.size();
  for (auto [I, S] : enumerate(InstSets))
    if (!S)
      InstSet[I] = UnnamedSet;

  uint64_t NumSetNames = 0;
  for (const std::vector<unsigned> *S : Sets)
    NumSetNames += S->size();

  IfDefEmitter IfDef(OS, "GET_X86_NOS_FEATURE_NAMES");
  NamespaceEmitter NS(OS, "llvm::X86");

  OS << "// 機能の名前（byte の昇順）。\n";
  OS << "static constexpr StringLiteral NOSFeatureNames[] = {\n";
  for (unsigned I : Order)
    OS << "  \"" << Names[I] << "\",\n";
  OS << "};\n\n";

  OS << "// 組ごとの名前の添字を、組の順に並べた物。\n";
  OS << "static constexpr " << getMinimalTypeForRange(Names.size())
     << " NOSFeatureSetNames[] = {\n";
  for (auto [I, S] : enumerate(Sets)) {
    OS << "  /* " << I << " */";
    for (unsigned N : *S)
      OS << " " << N << ",";
    OS << " //";
    for (unsigned N : *S)
      OS << " " << Names[Order[N]];
    OS << "\n";
  }
  if (NumSetNames == 0)
    OS << "  0,\n";
  OS << "};\n\n";

  OS << "// 組 S の名前は NOSFeatureSetNames の [NOSFeatureSetBegin[S], "
        "NOSFeatureSetBegin[S + 1])。\n";
  OS << "static constexpr " << getMinimalTypeForRange(NumSetNames)
     << " NOSFeatureSetBegin[] = {\n";
  uint64_t Begin = 0;
  for (const std::vector<unsigned> *S : Sets) {
    OS << "  " << Begin << ",\n";
    Begin += S->size();
  }
  OS << "  " << Begin << ",\n};\n\n";

  OS << "// 名前を決められない命令の組の番号。\n";
  OS << "static constexpr " << getMinimalTypeForRange(UnnamedSet)
     << " NOSUnnamedFeatureSet = " << UnnamedSet << ";\n\n";

  OS << "// 命令の番号ごとの組の番号。\n";
  OS << "static constexpr " << getMinimalTypeForRange(UnnamedSet)
     << " NOSInstrFeatureSet[] = {\n";
  for (auto [I, Inst] : enumerate(Insts))
    OS << "  " << InstSet[I] << ", // " << Inst->TheDef->getName() << "\n";
  OS << "};\n";
}

static TableGen::Emitter::OptClass<X86NOSFeatureNamesEmitter>
    X("gen-x86-nos-feature-names",
      "Generate the CPU feature names each X86 instruction requires");
