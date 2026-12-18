//===- Driver.cpp ---------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// nos-link の入口（docs/nos.md の 6 章）：引数を読み、入力を読み、アーキテクチャーごとに名前を解き、出力の種類ごとの
// 書き手に渡す。
//
//===----------------------------------------------------------------------===//

#include "Config.h"
#include "Image.h"
#include "InputFiles.h"
#include "LTO.h"
#include "MarkLive.h"
#include "Partial.h"
#include "Symbols.h"
#include "Uefi.h"
#include "lld/Common/Args.h"
#include "lld/Common/CommonLinkerContext.h"
#include "lld/Common/Driver.h"
#include "lld/Common/ErrorHandler.h"
#include "lld/Common/Version.h"
#include "llvm/Option/Arg.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Option/OptTable.h"
#include "llvm/Support/MemoryBuffer.h"

using namespace llvm;
using namespace llvm::opt;

namespace lld::nos {

Ctx ctx;

void Ctx::reset() { *this = Ctx(); }

namespace {

enum {
  OPT_INVALID = 0,
#define OPTION(...) LLVM_MAKE_OPT_ID(__VA_ARGS__),
#include "Options.inc"
#undef OPTION
};

#define OPTTABLE_STR_TABLE_CODE
#include "Options.inc"
#undef OPTTABLE_STR_TABLE_CODE

#define OPTTABLE_PREFIXES_TABLE_CODE
#include "Options.inc"
#undef OPTTABLE_PREFIXES_TABLE_CODE

constexpr OptTable::Info optInfo[] = {
#define OPTION(PREFIX, NAME, ID, KIND, GROUP, ALIAS, ALIASARGS, FLAGS,         \
               VISIBILITY, PARAM, HELPTEXT, HELPTEXTSFORVARIANTS, METAVAR,     \
               VALUES, SUBCOMMANDIDS_OFFSET)                                   \
  {PREFIX,                                                                     \
   NAME,                                                                       \
   HELPTEXT,                                                                   \
   HELPTEXTSFORVARIANTS,                                                       \
   METAVAR,                                                                    \
   OPT_##ID,                                                                   \
   Option::KIND##Class,                                                        \
   PARAM,                                                                      \
   FLAGS,                                                                      \
   VISIBILITY,                                                                 \
   OPT_##GROUP,                                                                \
   OPT_##ALIAS,                                                                \
   ALIASARGS,                                                                  \
   VALUES,                                                                     \
   SUBCOMMANDIDS_OFFSET},
#include "Options.inc"
#undef OPTION
};

class NosOptTable : public GenericOptTable {
public:
  NosOptTable() : GenericOptTable(OptionStrTable, OptionPrefixesTable, optInfo) {}
};

/// 出力の種類の名前（docs/nos.md の 6 章）
struct KindRule {
  StringRef name;
  OutputKind kind;
};

const KindRule kindRules[] = {
    {"program", OutputKind::Program}, {"library", OutputKind::Library},
    {"driver", OutputKind::Driver},   {"kernel", OutputKind::Kernel},
    {"object", OutputKind::Object},   {"uefi", OutputKind::Uefi},
};

/// リンクの時の最適化の型の名前（docs/nos.md の 6 章）
struct LTORule {
  StringRef name;
  LTOMode mode;
};

const LTORule ltoRules[] = {
    {"none", LTOMode::None}, {"thin", LTOMode::Thin}, {"full", LTOMode::Full}};

/// 最適化の水準の名前（tsuki の --optimize= と同じ名前）と、中間表現の最適化の水準。大きさの水準は、関数の属性が持つ。
struct OptimizeRule {
  StringRef name;
  unsigned level;
};

const OptimizeRule optimizeRules[] = {
    {"none", 0}, {"debug", 1}, {"fast", 3}, {"size", 2}, {"minsize", 2}};

/// 表 rules の中の、引数 a の値の名前の項。無ければ誤りにして nullptr
template <typename Rule, size_t N>
const Rule *chooseRule(const Arg *a, const Rule (&rules)[N]) {
  const Rule *r =
      find_if(rules, [&](const Rule &x) { return x.name == a->getValue(); });
  if (r != std::end(rules))
    return r;
  std::string names;
  for (const Rule &x : rules)
    names += (names.empty() ? "" : "、") + x.name.str();
  error(a->getSpelling() + a->getValue() + "：知らない値（" + names + "）");
  return nullptr;
}

StringRef kindName(OutputKind k) {
  return find_if(kindRules, [&](const KindRule &r) { return r.kind == k; })->name;
}

/// イメージの名前を持つか（頭の name：docs/nos.md の 3.1）
bool kindNamed(OutputKind k) {
  return outputIsImageKind(k) &&
         (nos_rule_file(static_cast<uint64_t>(k))->flags & NOS_FILE_RULE_NAMED);
}

/// 入口を持つか（ARCHITECTURES の入口：docs/nos.md の 3.11。UEFI のアプリケーションは PE の入口）
bool kindEntry(OutputKind k) {
  if (k == OutputKind::Uefi)
    return true;
  return outputIsImageKind(k) &&
         (nos_rule_file(static_cast<uint64_t>(k))->flags & NOS_FILE_RULE_ENTRY);
}

void parseArgs(const InputArgList &args) {
  Config &c = ctx.arg;
  for (const Arg *a : args.filtered(OPT_UNKNOWN))
    error("知らない引数：" + a->getAsString(args));
  for (const Arg *a : args.filtered(OPT_INPUT))
    c.inputs.push_back(a->getValue());

  if (const Arg *a = args.getLastArg(OPT_out))
    c.out = a->getValue();
  else
    error("--out= が無い");

  const Arg *kind = args.getLastArg(OPT_kind);
  if (!kind) {
    error("--kind= が無い（program、library、driver、kernel、object、uefi）");
    return;
  }
  const KindRule *rule = find_if(kindRules, [&](const KindRule &r) {
    return r.name == kind->getValue();
  });
  if (rule == std::end(kindRules)) {
    error("--kind=" + Twine(kind->getValue()) +
          "：知らない種類（program、library、driver、kernel、object、uefi）");
    return;
  }
  c.kind = rule->kind;

  if (const Arg *a = args.getLastArg(OPT_name)) {
    c.name = a->getValue();
    c.hasName = true;
  }
  if (const Arg *a = args.getLastArg(OPT_entry)) {
    c.entry = a->getValue();
    c.hasEntry = true;
  }
  if (kindNamed(c.kind) != c.hasName)
    error(c.hasName ? "--kind=" + rule->name + " は --name= を持てない"
                    : "--kind=" + rule->name + " は --name= が要る");
  if (c.hasName && c.name.empty())
    error("--name= が空");
  if (kindEntry(c.kind) != c.hasEntry)
    error(c.hasEntry ? "--kind=" + rule->name + " は --entry= を持てない"
                     : "--kind=" + rule->name + " は --entry= が要る");

  for (const Arg *a : args.filtered(OPT_attach)) {
    auto [name, path] = StringRef(a->getValue()).split('=');
    if (name.empty() || path.empty()) {
      error("--attach=" + Twine(a->getValue()) + "：形は --attach=<名>=<パス>");
      continue;
    }
    c.attach.push_back({name.str(), path.str()});
  }
  if (const Arg *a = args.getLastArg(OPT_exports)) {
    c.exportsPath = a->getValue();
    c.hasExports = true;
  }
  if (const Arg *a = args.getLastArg(OPT_debug_out))
    c.debugOut = a->getValue();
  if (const Arg *a = args.getLastArg(OPT_lto))
    if (const LTORule *r = chooseRule(a, ltoRules))
      c.lto = r->mode;
  if (const Arg *a = args.getLastArg(OPT_optimize)) {
    if (c.lto == LTOMode::None)
      error(a->getAsString(args) + " は --lto=thin か --lto=full と使う");
    else if (const OptimizeRule *r = chooseRule(a, optimizeRules))
      c.optimizeLevel = r->level;
  }
  // 添付のデータと .NDBG はイメージのもの（docs/nos.md の 3.9、10 章）
  if (!outputIsImageKind(c.kind)) {
    if (!c.attach.empty())
      error("--kind=" + rule->name + " は --attach= を持てない（添付のデータはイメージの表）");
    if (!c.debugOut.empty())
      error("--kind=" + rule->name + " は --debug-out= を持てない（.NDBG はイメージの位置で引く）");
    if (c.hasExports)
      error("--kind=" + rule->name + " は --exports= を持てない（エクスポートはイメージの表）");
  }
}

void readExports() {
  if (!ctx.arg.hasExports)
    return;
  ErrorOr<std::unique_ptr<MemoryBuffer>> mb =
      MemoryBuffer::getFile(ctx.arg.exportsPath, /*IsText=*/true);
  if (std::error_code ec = mb.getError()) {
    error(ctx.arg.exportsPath + "：開けない：" + ec.message());
    return;
  }
  SmallVector<StringRef, 0> lines;
  (*mb)->getBuffer().split(lines, '\n', /*MaxSplit=*/-1, /*KeepEmpty=*/false);
  for (StringRef line : lines)
    if (StringRef name = line.trim(); !name.empty())
      ctx.exportNames.insert(name);
}

void readAttached() {
  for (const AttachSpec &a : ctx.arg.attach) {
    ErrorOr<std::unique_ptr<MemoryBuffer>> mb =
        MemoryBuffer::getFile(a.path, /*IsText=*/false,
                              /*RequiresNullTerminator=*/false);
    if (std::error_code ec = mb.getError()) {
      error(a.path + "：開けない：" + ec.message());
      continue;
    }
    ArrayRef<uint8_t> data(
        reinterpret_cast<const uint8_t *>((*mb)->getBufferStart()),
        (*mb)->getBufferSize());
    ctx.buffers.push_back(std::move(*mb));
    ctx.attachedFiles.push_back({a.name, data});
  }
}

void linkerMain(ArrayRef<const char *> argv) {
  NosOptTable table;
  unsigned missingIndex, missingCount;
  InputArgList args = table.ParseArgs(argv.slice(1), missingIndex, missingCount);
  if (missingCount)
    error(Twine(args.getArgString(missingIndex)) + "：値が無い");
  if (args.hasArg(OPT_help)) {
    table.printHelp(lld::outs(), (std::string(argv[0]) + " [引数] 入力…").c_str(),
                    "Nocturne のリンカー", false, true);
    return;
  }
  if (args.hasArg(OPT_version)) {
    lld::outs() << getLLDVersion() << "\n";
    return;
  }
  parseArgs(args);
  if (errorCount())
    return;

  for (const std::string &path : ctx.arg.inputs)
    addInputFile(path);
  readAttached();
  readExports();
  if (errorCount())
    return;
  compileIR();
  if (errorCount())
    return;
  if (ctx.objects.empty()) {
    error("入力に .NOBJ が無い");
    return;
  }

  OutputKind kind = ctx.arg.kind;
  makePartitions();
  if (!outputIsImageKind(kind)) {
    std::string flag = "--kind=" + kindName(kind).str();
    if (ctx.partitions.size() != 1)
      error(flag + " は、一つのアーキテクチャーのオブジェクトだけを受ける（docs/nos.md の 6 章）");
    if (!ctx.libraries.empty())
      error(flag + " は、インポートの相手のイメージを受けない");
  }
  if (errorCount())
    return;

  for (const std::unique_ptr<Partition> &p : ctx.partitions)
    resolveSymbols(*p);
  if (errorCount())
    return;

  switch (kind) {
  case OutputKind::Object:
    writeObject();
    return;
  case OutputKind::Uefi:
    markLive(*ctx.partitions.front());
    if (!errorCount())
      writeUefi();
    return;
  default:
    checkSameInterface();
    for (const std::unique_ptr<Partition> &p : ctx.partitions)
      markLive(*p);
    if (!errorCount())
      writeImage();
    return;
  }
}

} // namespace

bool link(ArrayRef<const char *> args, raw_ostream &stdoutOS,
          raw_ostream &stderrOS, bool exitEarly, bool disableOutput) {
  // unsafeLldMain が解放する
  auto *context = new CommonLinkerContext;
  context->e.initialize(stdoutOS, stderrOS, exitEarly, disableOutput);
  context->e.cleanupCallback = []() { ctx.reset(); };
  context->e.logName = args::getFilenameWithoutExe(args[0]);
  linkerMain(args);
  return errorCount() == 0;
}

} // namespace lld::nos
