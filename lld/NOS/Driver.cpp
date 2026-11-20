//===- Driver.cpp ---------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// nos-link の入口。引数を読み、入力を読み、段を順に呼ぶ：
//   読み込み → リンカーの定義 → FDE を関数に結ぶ → 不要セクションの削除 →
//   宣言 → アンワインドの表 → リロケーションの走査 → MERGE → 配置 → 書く
// 部分リンクは、読み込みの後に全部を残して書く。
//
//===----------------------------------------------------------------------===//

#include "lld/Common/Driver.h"
#include "Config.h"
#include "Declarations.h"
#include "InputFiles.h"
#include "Layout.h"
#include "MarkLive.h"
#include "Relocations.h"
#include "Symbols.h"
#include "Synthetic.h"
#include "Unwind.h"
#include "Writer.h"
#include "lld/Common/Args.h"
#include "lld/Common/CommonLinkerContext.h"
#include "lld/Common/ErrorHandler.h"
#include "lld/Common/Memory.h"
#include "lld/Common/Version.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/Option/Arg.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Option/Option.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/TargetParser/Host.h"
#include "llvm/TargetParser/Triple.h"
#include <optional>

using namespace llvm;
using namespace llvm::opt;

namespace lld::nos {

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

constexpr opt::OptTable::Info optInfo[] = {
#define OPTION(PREFIX, NAME, ID, KIND, GROUP, ALIAS, ALIASARGS, FLAGS,         \
               VISIBILITY, PARAM, HELPTEXT, HELPTEXTSFORVARIANTS, METAVAR,     \
               VALUES, SUBCOMMANDIDS_OFFSET)                                   \
  {PREFIX,                                                                     \
   NAME,                                                                       \
   HELPTEXT,                                                                   \
   HELPTEXTSFORVARIANTS,                                                       \
   METAVAR,                                                                    \
   OPT_##ID,                                                                   \
   opt::Option::KIND##Class,                                                   \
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

class NosOptTable : public opt::GenericOptTable {
public:
  NosOptTable()
      : GenericOptTable(OptionStrTable, OptionPrefixesTable, optInfo) {}
};

class LinkerDriver {
public:
  explicit LinkerDriver(Ctx &ctx) : ctx(ctx) {}
  void run(ArrayRef<const char *> argv);

private:
  opt::InputArgList parse(ArrayRef<const char *> argv);
  void printHelp() const;
  void readConfig(const opt::InputArgList &args);
  void readKernelRange(StringRef value);
  void checkKind(const opt::InputArgList &args);
  std::optional<MemoryBufferRef> readFile(StringRef path);
  void readList(StringRef path, bool exports);
  void createFiles(const opt::InputArgList &args);
  void addFile(StringRef path, bool lazy);
  void addLibrary(StringRef name);
  void load(ObjectFile *f);
  void loadPending();
  void referenceRoots();
  void defineLinkerSymbols();
  void linkImage();

  Ctx &ctx;
  NosOptTable table;
};
} // namespace

opt::InputArgList LinkerDriver::parse(ArrayRef<const char *> argv) {
  SmallVector<const char *, 256> vec(argv.begin(), argv.end());
  // 応答ファイル（@ファイル）は、ホストの書き方（clang が書く形）で読む。
  cl::ExpandResponseFiles(saver(),
                          Triple(sys::getProcessTriple()).isOSWindows()
                              ? cl::TokenizeWindowsCommandLine
                              : cl::TokenizeGNUCommandLine,
                          vec);
  unsigned missingIndex, missingCount;
  opt::InputArgList args = table.ParseArgs(vec, missingIndex, missingCount);
  if (missingCount)
    error(Twine(args.getArgString(missingIndex)) + " の値が無い");
  for (const opt::Arg *a : args.filtered(OPT_UNKNOWN))
    error("知らない引数：" + a->getAsString(args));
  return args;
}

void LinkerDriver::printHelp() const {
  raw_ostream &os = lld::outs();
  os << "使い方：nos-link [引数] <ファイル>...\n"
        "ファイルは .NOS のオブジェクトとアーカイブ。@<ファイル> "
        "は応答ファイル。"
        "\n\n";
  for (unsigned id = OPT_INVALID + 1; id <= table.getNumOptions(); id++) {
    StringRef help = table.getOptionHelpText(id);
    if (help.empty())
      continue;
    opt::Option opt = table.getOption(id);
    std::string name = opt.getPrefixedName().str();
    StringRef meta = table.getOptionMetaVar(id);
    if (!meta.empty())
      name +=
          (opt.getKind() == opt::Option::JoinedClass ? "" : " ") + meta.str();
    os << "  " << name << "\n      " << help << "\n";
  }
}

static std::optional<OutputKind> parseKind(StringRef s) {
  return StringSwitch<std::optional<OutputKind>>(s)
      .Case("program", OutputKind::Program)
      .Case("library", OutputKind::Library)
      .Case("driver", OutputKind::Driver)
      .Case("kernel", OutputKind::Kernel)
      .Case("object", OutputKind::Object)
      .Case("uefi", OutputKind::Uefi)
      .Default(std::nullopt);
}

std::optional<MemoryBufferRef> LinkerDriver::readFile(StringRef path) {
  ErrorOr<std::unique_ptr<MemoryBuffer>> mb =
      MemoryBuffer::getFile(path, /*IsText=*/false,
                            /*RequiresNullTerminator=*/false);
  if (!mb) {
    error(path + " を開けない：" + mb.getError().message());
    return std::nullopt;
  }
  MemoryBufferRef ref = (*mb)->getMemBufferRef();
  make<std::unique_ptr<MemoryBuffer>>(std::move(*mb)); // リンクの終わりまで持つ
  return ref;
}

// 一行に「プロバイダー シンボル」（間は空白かタブ）。空の行と # で始まる行は
// 読まない。
void LinkerDriver::readList(StringRef path, bool exports) {
  std::optional<MemoryBufferRef> mb = readFile(path);
  if (!mb)
    return;
  for (StringRef line : args::getLines(*mb)) {
    SmallVector<StringRef, 3> words;
    SplitString(line, words);
    if (words.size() != 2) {
      error(path + "：行「" + line + "」が「プロバイダー シンボル」の形でない");
      continue;
    }
    if (exports) {
      ctx.arg.exports.push_back({words[0], words[1]});
      continue;
    }
    auto [it, inserted] =
        ctx.arg.imports.try_emplace(CachedHashStringRef(words[1]), words[0]);
    if (!inserted && it->second != words[0])
      error(path + "：インポートの候補 " + words[1] + " のプロバイダーが " +
            it->second + " と " + words[0] + " の二つある");
  }
}

// <段数>,<イメージの下限>,<イメージの上限>,<ダイレクトマップの下限>,<上限>。
// 数は 10 進か 0x で始まる 16 進。
void LinkerDriver::readKernelRange(StringRef value) {
  SmallVector<StringRef, 5> fields;
  value.split(fields, ',');
  uint64_t v[5];
  bool ok = fields.size() == 5;
  for (size_t i = 0; ok && i < 5; i++)
    ok = !fields[i].trim().getAsInteger(0, v[i]);
  if (!ok || (v[0] != 4 && v[0] != 5) || v[1] >= v[2] || v[3] >= v[4]) {
    error("--kernel-range=" + value +
          "：段数（4 か 5）と、二つの範囲 [下限, 上限) の形でない");
    return;
  }
  for (const KernelRange &k : ctx.arg.kernelRanges)
    if (k.levels == v[0])
      error("--kernel-range の " + Twine(v[0]) + " 段が二つある");
  ctx.arg.kernelRanges.push_back({uint32_t(v[0]), v[1], v[2], v[3], v[4]});
}

void LinkerDriver::readConfig(const opt::InputArgList &args) {
  StringRef kind = args.getLastArgValue(OPT_kind);
  if (std::optional<OutputKind> k = parseKind(kind))
    ctx.arg.kind = *k;
  else
    error("--kind=" + kind +
          "：出力の種類（program、library、driver、kernel、object、uefi）が"
          "無いか、知らない");
  ctx.arg.output = args.getLastArgValue(OPT_output);
  if (ctx.arg.output.empty())
    error("出力のファイル（-o）が無い");
  ctx.arg.entry = args.getLastArgValue(OPT_entry);
  ctx.arg.strip = args.hasArg(OPT_strip);
  for (const opt::Arg *a : args.filtered(OPT_library_path))
    ctx.arg.searchPaths.push_back(a->getValue());
  for (const opt::Arg *a : args.filtered(OPT_undefined))
    ctx.arg.undefined.push_back(a->getValue());
  for (const opt::Arg *a : args.filtered(OPT_imports))
    readList(a->getValue(), false);
  for (const opt::Arg *a : args.filtered(OPT_exports))
    readList(a->getValue(), true);
  for (const opt::Arg *a :
       args.filtered(OPT_keep_global, OPT_keep_global_list)) {
    ctx.arg.keepAllGlobals = false;
    if (a->getOption().getID() == OPT_keep_global) {
      ctx.arg.keepGlobals.insert(CachedHashStringRef(a->getValue()));
      continue;
    }
    if (std::optional<MemoryBufferRef> mb = readFile(a->getValue()))
      for (StringRef name : args::getLines(*mb))
        ctx.arg.keepGlobals.insert(CachedHashStringRef(name));
  }
  for (const opt::Arg *a : args.filtered(OPT_kernel_range))
    readKernelRange(a->getValue());
  checkKind(args);
}

// 出力の種類が使わない引数はエラーにする。
void LinkerDriver::checkKind(const opt::InputArgList &args) {
  OutputKind kind = ctx.arg.kind;
  bool object = kind == OutputKind::Object;
  if (object != ctx.arg.entry.empty())
    error(object ? "--entry は object の出力に使えない"
                 : "エントリーポイント（--entry）が無い");
  if (kind != OutputKind::Driver && args.hasArg(OPT_imports))
    error("--imports は driver の出力だけに使える");
  if (kind != OutputKind::Kernel && kind != OutputKind::Library &&
      args.hasArg(OPT_exports))
    error("--exports は kernel と library の出力だけに使える");
  if (!object && args.hasArg(OPT_keep_global, OPT_keep_global_list))
    error("--keep-global と --keep-global-list は object の出力だけに使える");
  if ((kind == OutputKind::Kernel) != !ctx.arg.kernelRanges.empty())
    error(kind == OutputKind::Kernel
              ? "kernel の出力には --kernel-range が要る"
              : "--kernel-range は kernel の出力だけに使える");
  if ((object || kind == OutputKind::Uefi) && ctx.arg.strip)
    error("--strip は .NOS のイメージ（program、library、driver、kernel）だけ"
          "に使える");
}

void LinkerDriver::load(ObjectFile *f) {
  if (f->load(ctx))
    ctx.objects.push_back(f);
}

// 読んだファイルの参照で、遅延の定義のファイルが pending に足される。一回
// ごとに一つ読む。同じファイルは二度足されない（アーカイブのメンバーは
// extracted、--start-lib のファイルは fetched で一度だけ）ので、読むファイル
// の数は入力のオブジェクトの数で止まる。
void LinkerDriver::loadPending() {
  std::vector<ObjectFile *> &pending = ctx.symtab->pending;
  for (size_t i = 0; i < pending.size(); i++)
    load(pending[i]);
  pending.clear();
}

void LinkerDriver::addFile(StringRef path, bool lazy) {
  std::optional<MemoryBufferRef> mb = readFile(path);
  if (!mb)
    return;
  ArrayRef<uint8_t> data = arrayRefFromStringRef(mb->getBuffer());
  StringRef name = saver().save(path);
  std::optional<uint32_t> kind = nosKind(data);
  if (kind == NOS_KIND_OBJECT) {
    auto *f = make<ObjectFile>(data, name);
    if (!f->open())
      return;
    if (!lazy) {
      load(f);
    } else {
      f->lazy = true;
      for (StringRef sym : f->definedNames())
        ctx.symtab->defineLazy(ctx.symtab->insert(sym), f, nullptr, 0);
    }
  } else if (kind == NOS_KIND_ARCHIVE) {
    make<ArchiveFile>(data, name)->open(ctx);
  } else {
    error(path + "：.NOS のオブジェクトかアーカイブではない");
    return;
  }
  loadPending();
}

void LinkerDriver::addLibrary(StringRef name) {
  for (StringRef dir : ctx.arg.searchPaths) {
    SmallString<128> path(dir);
    sys::path::append(path, "lib" + name + ".a");
    if (sys::fs::exists(path)) {
      addFile(path, false);
      return;
    }
  }
  error("-l" + name + "：lib" + name + ".a が -L のフォルダーに無い");
}

void LinkerDriver::createFiles(const opt::InputArgList &args) {
  bool inLib = false;
  for (const opt::Arg *a : args) {
    switch (a->getOption().getID()) {
    case OPT_INPUT:
      addFile(a->getValue(), inLib);
      break;
    case OPT_library:
      addLibrary(a->getValue());
      break;
    case OPT_start_lib:
      if (inLib)
        error("--start-lib の中に --start-lib がある");
      inLib = true;
      break;
    case OPT_end_lib:
      if (!inLib)
        error("--start-lib の無い --end-lib");
      inLib = false;
      break;
    }
  }
  if (inLib)
    error("--start-lib が --end-lib で閉じていない");
}

// リンカー自身の参照：エントリーポイント、-u、エクスポート。アーカイブから
// 読み、不要セクションの削除の根になる。
void LinkerDriver::referenceRoots() {
  auto root = [&](StringRef name) {
    ctx.symtab->reference(ctx.symtab->insert(name), /*weak=*/false,
                          NOS_SYMBOL_NONE, NOS_VISIBILITY_EXPORTABLE);
  };
  if (!ctx.arg.entry.empty())
    root(ctx.arg.entry);
  for (StringRef name : ctx.arg.undefined)
    root(name);
  for (const ListedName &e : ctx.arg.exports)
    root(e.name);
}

// 参照された __section_first_<名前>、__section_end_<名前>、_TLS_MODULE_BASE_。
void LinkerDriver::defineLinkerSymbols() {
  for (auto &[key, array] : ctx.arrays) {
    if (Symbol *s = ctx.symtab->find(("__section_first_" + array->name).str()))
      ctx.symtab->defineLinker(s, Symbol::Kind::ArrayFirst, array);
    if (Symbol *s = ctx.symtab->find(("__section_end_" + array->name).str()))
      ctx.symtab->defineLinker(s, Symbol::Kind::ArrayEnd, array);
  }
  if (ctx.runsInProcess())
    if (Symbol *s = ctx.symtab->find("_TLS_MODULE_BASE_"))
      ctx.symtab->defineLinker(s, Symbol::Kind::TlsBase, nullptr);
}

void LinkerDriver::linkImage() {
  defineLinkerSymbols();
  if (ctx.runsInProcess())
    attachFdes(ctx);
  markLive(ctx);
  Declarations decl = collectDeclarations(ctx);
  if (ctx.runsInProcess())
    buildUnwind(ctx);
  scanRelocations(ctx, decl);
  if (errorCount())
    return;
  mergeSections(ctx);
  // UEFI の PE32+ は、ヘッダーをアドレス 0 のページに置く。
  ImageLayout layout =
      layoutImage(ctx, ctx.arg.kind == OutputKind::Uefi ? 0x1000 : 0);
  std::optional<uint64_t> entry = entryAddress(ctx);
  if (errorCount() || !entry)
    return;
  if (ctx.arg.kind == OutputKind::Uefi)
    writeUefi(ctx, layout, *entry);
  else
    writeImage(ctx, decl, layout, *entry);
}

void LinkerDriver::run(ArrayRef<const char *> argv) {
  opt::InputArgList args = parse(argv);
  if (args.hasArg(OPT_help)) {
    printHelp();
    return;
  }
  if (args.hasArg(OPT_version) || args.hasArg(OPT_v)) {
    lld::outs() << getLLDVersion() << "\n";
    if (args.hasArg(OPT_version))
      return;
  }
  if (const opt::Arg *a = args.getLastArg(OPT_error_limit)) {
    uint64_t n;
    if (StringRef(a->getValue()).getAsInteger(10, n))
      error("--error-limit=" + Twine(a->getValue()) + "：数ではない");
    else
      errorHandler().errorLimit = n;
  }
  readConfig(args);
  if (errorCount())
    return;
  ctx.symtab = make<SymbolTable>();
  referenceRoots();
  createFiles(args);
  if (ctx.objects.empty() && !errorCount())
    error("入力のオブジェクトが無い");
  if (errorCount())
    return;
  if (ctx.arg.kind == OutputKind::Object) {
    markAllLive(ctx);
    writePartial(ctx);
    return;
  }
  linkImage();
}

bool link(ArrayRef<const char *> args, raw_ostream &stdoutOS,
          raw_ostream &stderrOS, bool exitEarly, bool disableOutput) {
  // unsafeLldMain がリンクの後に消す。
  auto *context = new CommonLinkerContext;
  context->e.initialize(stdoutOS, stderrOS, exitEarly, disableOutput);
  context->e.logName = args::getFilenameWithoutExe(args[0]);
  context->e.errorLabel = "エラー";
  context->e.warningLabel = "警告";
  context->e.errorLimitExceededMsg =
      "エラーが多いので止める（--error-limit=0 で全部を出す）";
  Ctx &ctx = *make<Ctx>();
  LinkerDriver(ctx).run(args.slice(1));
  return errorCount() == 0;
}

} // namespace lld::nos
