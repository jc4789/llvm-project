//===- LTO.cpp ------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// リンクの時の最適化（docs/nos.md の 5.7）。
//
// 中間表現の翻訳単位が残るかは、最適化の前に、モジュールの要約の参照でたどって決める。根は、入口、エクスポート、コードの
// オブジェクトに現れる名前、コードの生成が呼ぶことのある名前で、残る翻訳単位の @llvm.used と構築子と破棄子の表も根に
// なる。名前の定義は、入力の順で最初の物が勝ち、REPEATABLE の定義のどれかがエクスポートなら最初のエクスポートの物が
// 勝つ（5.2）。残る翻訳単位だけを最適化に渡すので、使わない翻訳単位の構築子は走らない（5.5）。
//
// 最適化が出すコードのオブジェクトは、最初の中間表現の翻訳単位の場所に置き、後のリンクは普通の入力として扱う。
//
//===----------------------------------------------------------------------===//

#include "LTO.h"
#include "Config.h"
#include "InputFiles.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/Bitcode/BitcodeReader.h"
#include "llvm/IR/GlobalValue.h"
#include "llvm/IR/ModuleSummaryIndex.h"
#include "llvm/LTO/Config.h"
#include "llvm/LTO/LTO.h"
#include "llvm/Object/NOS.h"
#include "llvm/Support/Caching.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/StringSaver.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Support/Threading.h"
#include "llvm/TargetParser/Triple.h"
#include <algorithm>
#include <set>

using namespace llvm;
using namespace llvm::object;

namespace lld::nos {

namespace {

using GUID = GlobalValue::GUID;

GUID guidOf(StringRef name) {
  return GlobalValue::getGUIDAssumingExternalLinkage(
      GlobalValue::dropLLVMManglingEscape(name));
}

/// 残る翻訳単位で根になる大域の名前
constexpr StringLiteral unitRoots[] = {"llvm.used", "llvm.global_ctors",
                                       "llvm.global_dtors"};

/// 中間表現の翻訳単位一つ
struct Unit {
  IRInput *input = nullptr;
  std::unique_ptr<lto::InputFile> file;
  /// bitcode のモジュールごとの要約
  std::vector<std::unique_ptr<ModuleSummaryIndex>> summaries;
  /// 全部のモジュールが要約を持つ
  bool summarized = true;
  bool live = false;
};

/// コードのオブジェクトに現れる名前
struct NativeName {
  /// 定義する最初のオブジェクトの入力の順。定義が無ければ UINT64_MAX
  uint64_t definedAt = UINT64_MAX;
  /// 全部の定義が REPEATABLE
  bool repeatable = true;
  const ObjectInput *definer = nullptr;
};

/// 一つのアーキテクチャーの中間表現の翻訳単位と、そのリンク
class IRLink {
public:
  explicit IRLink(StringRef architecture) : architecture(architecture) {}
  void run();

private:
  void readUnits();
  void readNatives();
  void markLiveUnits();
  void reach(GUID g);
  void liveUnit(Unit &u);
  void follow(Unit &u, GUID g);
  void checkDefinitions();
  std::vector<lto::SymbolResolution> resolve(const Unit &u, size_t index);
  void compile();

  bool nativeFirst(StringRef name, const Unit &u) const {
    auto it = natives.find(name);
    return it != natives.end() && it->second.definedAt < u.input->position;
  }

  StringRef architecture;
  Triple triple;
  std::vector<Unit> units;
  StringMap<NativeName> natives;
  /// コードの生成が自分で呼ぶことのある名前（memcpy など）
  StringSet<> libcalls;
  BumpPtrAllocator alloc;
  StringSaver saver{alloc};

  /// 名前（GUID）ごとの、定義を持つ翻訳単位（エクスポートの定義を先に）
  DenseMap<GUID, size_t> definer;
  DenseMap<GUID, uint64_t> nativeDefinedAt;
  DenseSet<GUID> reached;
  std::vector<GUID> work;
  /// 名前ごとの、勝つ定義を持つ翻訳単位（残る物だけ）
  StringMap<size_t> prevailing;
};

void IRLink::readUnits() {
  for (const std::unique_ptr<IRInput> &in : ctx.irInputs) {
    if (in->architecture != architecture)
      continue;
    MemoryBufferRef ref(toStringRef(in->module), in->path);
    Expected<std::unique_ptr<lto::InputFile>> file = lto::InputFile::create(ref);
    if (!file) {
      error(in->path + "：" + toString(file.takeError()));
      continue;
    }
    Triple t((*file)->getTargetTriple());
    if (getNOSArchitectureName(t.getArch()) != architecture) {
      error(in->path + "：中間表現の対象 " + t.str() +
            " が、オブジェクトのアーキテクチャー " + architecture + " と違う");
      continue;
    }
    if (triple.str().empty())
      triple = t;

    Unit u;
    u.input = in.get();
    u.file = std::move(*file);
    Expected<std::vector<BitcodeModule>> modules = getBitcodeModuleList(ref);
    if (!modules) {
      error(in->path + "：" + toString(modules.takeError()));
      continue;
    }
    for (BitcodeModule &m : *modules) {
      Expected<std::unique_ptr<ModuleSummaryIndex>> s = m.getSummary();
      if (!s) {
        error(in->path + "：" + toString(s.takeError()));
        continue;
      }
      if (*s)
        u.summaries.push_back(std::move(*s));
      else
        u.summarized = false;
    }
    units.push_back(std::move(u));
  }

  for (const char *name : lto::LTO::getRuntimeLibcallSymbols(triple))
    libcalls.insert(name);
  for (StringRef name : lto::LTO::getLibFuncSymbols(triple, saver))
    libcalls.insert(name);
}

void IRLink::readNatives() {
  for (const std::unique_ptr<ObjectInput> &o : ctx.objects) {
    if (o->architecture != architecture)
      continue;
    for (uint64_t i = 0; i < o->symbols.size(); ++i) {
      const nos_symbol &y = o->symbols[i];
      if (y.scope == NOS_SCOPE_LOCAL || (y.flags & NOS_SYM_IMPORT))
        continue;
      NativeName &n = natives[o->name(i)];
      if (!(y.flags & NOS_SYM_DEFINED))
        continue;
      n.repeatable &= (y.flags & NOS_SYM_REPEATABLE) != 0;
      if (o->order < n.definedAt) {
        n.definedAt = o->order;
        n.definer = o.get();
      }
    }
  }
  for (const StringMapEntry<NativeName> &e : natives)
    if (e.second.definedAt != UINT64_MAX)
      nativeDefinedAt[guidOf(e.first())] = e.second.definedAt;
}

void IRLink::reach(GUID g) {
  if (reached.insert(g).second)
    work.push_back(g);
}

void IRLink::follow(Unit &u, GUID g) {
  for (const std::unique_ptr<ModuleSummaryIndex> &index : u.summaries) {
    ValueInfo vi = index->getValueInfo(g);
    if (!vi)
      continue;
    for (const std::unique_ptr<GlobalValueSummary> &s : vi.getSummaryList()) {
      for (ValueInfo ref : s->refs())
        reach(ref.getGUID());
      if (const auto *f = dyn_cast<FunctionSummary>(s.get()))
        for (const FunctionSummary::EdgeTy &call : f->calls())
          reach(call.first.getGUID());
      if (const auto *a = dyn_cast<AliasSummary>(s.get());
          a && a->hasAliasee())
        reach(a->getAliaseeVI().getGUID());
    }
  }
}

void IRLink::liveUnit(Unit &u) {
  if (u.live)
    return;
  u.live = true;
  for (StringRef root : unitRoots)
    follow(u, guidOf(root));
}

void IRLink::markLiveUnits() {
  // 部分リンクは塊を捨てない（5.5）。要約の無いモジュールは参照をたどれない。
  if (ctx.arg.kind == OutputKind::Object ||
      any_of(units, [](const Unit &u) { return !u.summarized; })) {
    for (Unit &u : units)
      u.live = true;
    return;
  }

  // 名前を定義する翻訳単位は、勝つ定義（compile）と同じく、エクスポートの定義があればその最初の物、無ければ最初の物。
  for (size_t i = 0; i < units.size(); ++i)
    for (const lto::InputFile::Symbol &s : units[i].file->symbols())
      if (!s.isUndefined() && s.isDLLExport())
        definer.try_emplace(guidOf(s.getIRName().empty() ? s.getName() : s.getIRName()), i);
  for (size_t i = 0; i < units.size(); ++i)
    for (const std::unique_ptr<ModuleSummaryIndex> &index : units[i].summaries)
      for (const auto &[g, info] : *index)
        if (!info.getSummaryList().empty())
          definer.try_emplace(g, i);

  if (ctx.arg.hasEntry)
    reach(guidOf(ctx.arg.entry));
  for (const Unit &u : units)
    for (const lto::InputFile::Symbol &s : u.file->symbols())
      if (!s.isUndefined() && s.isDLLExport())
        reach(guidOf(s.getIRName().empty() ? s.getName() : s.getIRName()));
  for (const StringMapEntry<NativeName> &e : natives)
    reach(guidOf(e.first()));
  for (const auto &e : libcalls)
    reach(guidOf(e.first()));

  while (!work.empty()) {
    GUID g = work.back();
    work.pop_back();
    auto it = definer.find(g);
    if (it == definer.end())
      continue;
    Unit &u = units[it->second];
    if (auto n = nativeDefinedAt.find(g);
        n != nativeDefinedAt.end() && n->second < u.input->position)
      continue;
    liveUnit(u);
    follow(u, g);
  }
}

/// 中間表現の定義が、ほかの定義と二つになる時は誤りにする（5.2）。最適化は名前ごとに定義を一つ持ち、REPEATABLE でない
/// 二つ目を黙って捨てるので、ここで断る。
void IRLink::checkDefinitions() {
  StringMap<std::pair<const Unit *, bool>> seen;
  for (const Unit &u : units) {
    if (!u.live)
      continue;
    for (const lto::InputFile::Symbol &s : u.file->symbols()) {
      if (s.isUndefined())
        continue;
      bool repeatable = s.isWeak() || s.isCommon();
      StringRef name = s.getName();
      if (auto n = natives.find(name);
          n != natives.end() && n->second.definer &&
          !(repeatable && n->second.repeatable))
        error("「" + name + "」の定義が二つある：" + n->second.definer->path +
              " と " + u.input->path);
      auto [it, first] = seen.try_emplace(name, &u, repeatable);
      if (!first && !(repeatable && it->second.second))
        error("「" + name + "」の定義が二つある：" + it->second.first->input->path +
              " と " + u.input->path);
    }
  }
}

std::vector<lto::SymbolResolution> IRLink::resolve(const Unit &u, size_t index) {
  std::vector<lto::SymbolResolution> res;
  for (const lto::InputFile::Symbol &s : u.file->symbols()) {
    lto::SymbolResolution &r = res.emplace_back();
    if (s.isUndefined())
      continue;
    StringRef name = s.getName();
    r.Prevailing = prevailing.lookup(name) == index && !nativeFirst(name, u);
    if (!r.Prevailing)
      continue;
    // イメージの中の定義は、ほかのイメージに置き換えられない（名前は (name, shape) のインポートでだけ外へ結ぶ）。
    r.FinalDefinitionInLinkageUnit = true;
    r.VisibleToRegularObj = ctx.arg.kind == OutputKind::Object ||
                            s.isDLLExport() || natives.count(name) ||
                            libcalls.count(name) ||
                            (ctx.arg.hasEntry && name == ctx.arg.entry);
  }
  return res;
}

void IRLink::compile() {
  lto::Config c;
  c.OptLevel = ctx.arg.optimizeLevel;
  c.CGOptLevel = *CodeGenOpt::getLevel(ctx.arg.optimizeLevel);
  c.PTO.LoopVectorization = c.OptLevel > 1;
  c.PTO.SLPVectorization = c.OptLevel > 1;
  c.DiagHandler = diagnosticHandler;

  lto::ThinBackend backend =
      lto::createInProcessThinBackend(heavyweight_hardware_concurrency());
  lto::LTO lto(std::move(c), std::move(backend), /*ParallelCodeGenParallelismLevel=*/1,
               ctx.arg.lto == LTOMode::Thin ? lto::LTO::LTOK_UnifiedThin
                                            : lto::LTO::LTOK_UnifiedRegular);

  // 名前ごとの勝つ定義は入力の順で最初の物。ただし REPEATABLE の定義のどれかがエクスポートなら、最初のエクスポートの
  // 定義が勝つ：コードのオブジェクトの REPEATABLE が一つになる時と同じく、イメージはその名前をエクスポートする
  // （docs/nos.md の 5.7）。
  StringSet<> exportedPick;
  for (size_t i = 0; i < units.size(); ++i)
    if (units[i].live)
      for (const lto::InputFile::Symbol &s : units[i].file->symbols()) {
        if (s.isUndefined())
          continue;
        auto [it, first] = prevailing.try_emplace(s.getName(), i);
        if (s.isDLLExport() && (first || !exportedPick.contains(s.getName()))) {
          it->second = i;
          exportedPick.insert(s.getName());
        }
      }
  for (size_t i = 0; i < units.size(); ++i) {
    if (!units[i].live)
      continue;
    std::vector<lto::SymbolResolution> res = resolve(units[i], i);
    checkError(lto.add(std::move(units[i].file), res));
  }
  if (errorCount())
    return;

  std::vector<SmallString<0>> outputs(lto.getMaxTasks());
  auto addStream = [&](size_t task, const Twine &)
      -> Expected<std::unique_ptr<CachedFileStream>> {
    return std::make_unique<CachedFileStream>(
        std::make_unique<raw_svector_ostream>(outputs[task]));
  };
  checkError(lto.run(addStream));
  if (errorCount())
    return;

  // コードのオブジェクトを、最初の中間表現の翻訳単位の場所に置く。
  size_t before = ctx.objects.size();
  for (size_t task = 0; task < outputs.size(); ++task) {
    if (outputs[task].empty())
      continue;
    std::string path = ("（" + architecture + " のリンクの時のコード " +
                        Twine(task) + "）")
                           .str();
    std::unique_ptr<MemoryBuffer> mb =
        MemoryBuffer::getMemBufferCopy(outputs[task].str(), path);
    Expected<NOSFile> f = NOSFile::read(mb->getMemBufferRef());
    ctx.buffers.push_back(std::move(mb));
    if (!f) {
      error(path + "：" + toString(f.takeError()));
      continue;
    }
    if (ObjectInput *o = addObject(path, std::move(*f)))
      o->compiled = true;
  }
  uint64_t at = units.front().input->position;
  std::rotate(ctx.objects.begin() + at, ctx.objects.begin() + before,
              ctx.objects.end());
  for (size_t i = 0; i < ctx.objects.size(); ++i)
    ctx.objects[i]->order = i;
  // 後のアーキテクチャーの翻訳単位の場所も、足したオブジェクトの数だけ後ろになる
  for (const std::unique_ptr<IRInput> &in : ctx.irInputs)
    if (in->architecture != architecture && in->position >= at)
      in->position += ctx.objects.size() - before;
}

void IRLink::run() {
  readUnits();
  if (errorCount() || units.empty())
    return;
  readNatives();
  markLiveUnits();
  checkDefinitions();
  if (errorCount() || none_of(units, [](const Unit &u) { return u.live; }))
    return;
  compile();
}

} // namespace

void compileIR() {
  if (ctx.irInputs.empty())
    return;
  if (ctx.arg.lto == LTOMode::None) {
    error(ctx.irInputs.front()->path +
          "：中間表現の入力は、--lto=thin か --lto=full のリンクでコードにする（docs/nos.md の 5.7）");
    return;
  }

  InitializeAllTargets();
  InitializeAllTargetMCs();
  InitializeAllAsmPrinters();
  InitializeAllAsmParsers();

  std::set<StringRef> architectures;
  for (const std::unique_ptr<IRInput> &in : ctx.irInputs)
    architectures.insert(in->architecture);
  for (StringRef a : architectures)
    IRLink(a).run();
}

} // namespace lld::nos
