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
//   読み込み → リンカーの定義 → 入力のイメージで結ぶ → FDE を関数に結ぶ →
//   不要セクションの削除 → 宣言 → アンワインドの表 → リロケーションの走査 →
//   MERGE → 配置 → 書く
// 部分リンクは、読み込みの後に全部を残して書く。
//
//===----------------------------------------------------------------------===//

#include "lld/Common/Driver.h"
#include "Config.h"
#include "Declarations.h"
#include "Images.h"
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
  void checkKind(const opt::InputArgList &args);
  std::optional<MemoryBufferRef> readFile(StringRef path);
  void readExports(StringRef path);
  void createFiles(const opt::InputArgList &args);
  void addFile(StringRef path, bool lazy);
  void addLibrary(StringRef name);
  void load(ObjectFile *f);
  void addImage(ArrayRef<uint8_t> data, StringRef name);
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
        "ファイルは .NOS のオブジェクト、アーカイブ、リンクの入力のイメージ（.NLIB、.NKRN、プロバイダーを提供する .NOS）。@<ファイル> "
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

// エクスポートの一覧：一行に、空白かタブで区切った語。空の行と # で始まる行は
// 読まない。プロバイダー、エクスポートする名前の後ろに、次の語を任意の順に
// 置く：definition=<シンボル>（無ければ名前と同じ）、since=<minor>（無ければ
// 0）、旗 replaceable と exclusive、転送 forward=<プロバイダー>（転送の行は
// definition= と旗を持たない）。
void LinkerDriver::readExports(StringRef path) {
  std::optional<MemoryBufferRef> mb = readFile(path);
  if (!mb)
    return;
  uint32_t number = 0;
  SmallVector<StringRef, 0> lines;
  mb->getBuffer().split(lines, '\n');
  for (StringRef line : lines) {
    number++;
    line = line.trim();
    if (line.empty() || line.starts_with("#"))
      continue;
    std::string where = (path + ":" + Twine(number)).str();
    auto bad = [&](const Twine &why) {
      error(Twine(where) + "：" + why + "（行「" + line + "」）");
    };
    SmallVector<StringRef, 6> words;
    SplitString(line, words);
    if (words.size() < 2) {
      bad("プロバイダーとエクスポートする名前が無い");
      continue;
    }
    ExportRow row;
    row.provider = words[0];
    row.name = words[1];
    row.where = where;
    bool ok = true, unknown = false, hasDefinition = false;
    for (StringRef w : ArrayRef(words).drop_front(2)) {
      if (w.consume_front("definition=")) {
        ok &= !w.empty();
        row.definition = w;
        hasDefinition = true;
      } else if (w.consume_front("since=")) {
        ok &= !w.getAsInteger(10, row.since);
      } else if (w.consume_front("forward=")) {
        ok &= !w.empty();
        row.forward = w;
      } else if (w == "replaceable") {
        row.flags |= NOS_EXPORT_REPLACEABLE;
      } else if (w == "exclusive") {
        row.flags |= NOS_EXPORT_EXCLUSIVE;
      } else {
        bad("知らない語「" + w + "」");
        unknown = true;
      }
    }
    if (!ok)
      bad("語の値が無いか、since が数でない");
    if (!ok || unknown)
      continue;
    if (row.isForward() && (hasDefinition || row.flags)) {
      bad("転送の行は definition= と旗を持たない");
      continue;
    }
    if (!row.isForward() && !hasDefinition)
      row.definition = row.name;
    ctx.arg.exports.push_back(std::move(row));
  }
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
  for (const opt::Arg *a : args.filtered(OPT_exports))
    readExports(a->getValue());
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
  checkKind(args);
}

// 出力の種類が使わない引数はエラーにする。
void LinkerDriver::checkKind(const opt::InputArgList &args) {
  OutputKind kind = ctx.arg.kind;
  bool object = kind == OutputKind::Object;
  // ライブラリーのエントリーポイントは、プロセスのランタイム
  // （NOS_PROVIDER_PROCESS を提供するライブラリー）だけが持つ。宣言を読んだ
  // 後に確かめる（linkImage）。
  if (object && !ctx.arg.entry.empty())
    error("--entry は object の出力に使えない");
  if (!object && kind != OutputKind::Library && ctx.arg.entry.empty())
    error("エントリーポイント（--entry）が無い");
  if (kind != OutputKind::Kernel && kind != OutputKind::Library &&
      kind != OutputKind::Program && args.hasArg(OPT_exports))
    error("--exports は program、library、kernel の出力だけに使える");
  if (!object && args.hasArg(OPT_keep_global, OPT_keep_global_list))
    error("--keep-global と --keep-global-list は object の出力だけに使える");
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

// リンクの入力のイメージ：エクスポートと転送の項が、オブジェクトとアーカイブ
// に定義の無いシンボルを結ぶ（Images.cpp）。インポートを持てる出力だけが取る。
void LinkerDriver::addImage(ArrayRef<uint8_t> data, StringRef name) {
  if (!ctx.canImport()) {
    error(name + "：イメージをリンクの入力に取れるのは、インポートを持てる出力"
                 "（program、library、driver）だけ");
    return;
  }
  auto *f = make<ImageFile>(data, name);
  if (f->open())
    ctx.images.push_back(f);
}

void LinkerDriver::addFile(StringRef path, bool lazy) {
  std::optional<MemoryBufferRef> mb = readFile(path);
  if (!mb)
    return;
  ArrayRef<uint8_t> data = arrayRefFromStringRef(mb->getBuffer());
  StringRef name = saver().save(path);
  std::optional<uint32_t> kind = nosKind(data);
  if (kind == NOS_KIND_PROGRAM || kind == NOS_KIND_LIBRARY ||
      kind == NOS_KIND_KERNEL) {
    if (lazy)
      error(path + "：イメージは --start-lib の中に置けない");
    else
      addImage(data, name);
    return;
  }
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
    error(path + "：.NOS のオブジェクト、アーカイブ、リンクの入力になるイメージ"
                 "（.NLIB、.NKRN、プロバイダーを提供する .NOS）ではない");
    return;
  }
  loadPending();
}

// -L のフォルダーを順に、<名前>.NLIB、無ければ lib<名前>.a を探す。
void LinkerDriver::addLibrary(StringRef name) {
  for (StringRef dir : ctx.arg.searchPaths) {
    for (const std::string &file :
         {(name + ".NLIB").str(), ("lib" + name + ".a").str()}) {
      SmallString<128> path(dir);
      sys::path::append(path, file);
      if (sys::fs::exists(path)) {
        addFile(path, false);
        return;
      }
    }
  }
  error("-l" + name + "：" + name + ".NLIB も lib" + name +
        ".a も -L のフォルダーに無い");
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

// リンカー自身の参照：エントリーポイント、-u、エクスポートの定義の
// シンボル。アーカイブから読み、不要セクションの削除の根になる。転送の行は
// 自分の定義を持たない。
void LinkerDriver::referenceRoots() {
  auto root = [&](StringRef name) {
    ctx.symtab->reference(ctx.symtab->insert(name), /*weak=*/false,
                          NOS_SYMBOL_NONE);
  };
  if (!ctx.arg.entry.empty())
    root(ctx.arg.entry);
  for (StringRef name : ctx.arg.undefined)
    root(name);
  for (const ExportRow &e : ctx.arg.exports)
    if (!e.isForward())
      root(e.definition);
}

// 参照された __section_first_<名前>、__section_end_<名前>（名前は C の識別子）、
// _TLS_MODULE_BASE_、__dso_handle。WEAK の参照も数える。__dso_handle は
// イメージのベースで、C++ の破棄子の登録がイメージを見分ける値になる
// （インポートにもエクスポートにもならない）。その名前のセクションが入力に無い
// 配列は、セクションの無い配列として足す：長さ 0 で、Layout が先頭と終わりを
// イメージのベースにする。
void LinkerDriver::defineLinkerSymbols() {
  for (Symbol *s : ctx.symtab->symbols()) {
    if (!s->referenced)
      continue;
    StringRef name = s->name;
    Symbol::Kind kind;
    if (name.consume_front("__section_first_"))
      kind = Symbol::Kind::ArrayFirst;
    else if (name.consume_front("__section_end_"))
      kind = Symbol::Kind::ArrayEnd;
    else
      continue;
    if (!isCIdentifier(name))
      continue;
    NamedArray *&array = ctx.arrays[CachedHashStringRef(name)];
    if (!array) {
      array = make<NamedArray>();
      array->name = name;
    }
    ctx.symtab->defineLinker(s, kind, array);
  }
  if (ctx.runsInProcess())
    if (Symbol *s = ctx.symtab->find("_TLS_MODULE_BASE_"))
      ctx.symtab->defineLinker(s, Symbol::Kind::TlsBase, nullptr);
  if (Symbol *s = ctx.symtab->find("__dso_handle"); s && s->referenced)
    ctx.symtab->defineLinker(s, Symbol::Kind::ImageBase, nullptr);
}

void LinkerDriver::linkImage() {
  defineLinkerSymbols();
  resolveImages(ctx);
  if (ctx.runsInProcess())
    attachFdes(ctx);
  markLive(ctx);
  Declarations decl = collectDeclarations(ctx);
  // エントリーポイントを持つライブラリーは、プロセスのランタイムだけ。
  if (ctx.arg.kind == OutputKind::Library &&
      decl.providesProcess() == ctx.arg.entry.empty())
    error(ctx.arg.entry.empty()
              ? "プロセスのランタイム（NOS_PROVIDER_PROCESS）を提供するライブラリー"
                "にエントリーポイント（--entry）が無い"
              : "エントリーポイント（--entry）を持てるライブラリーは、プロセスの"
                "ランタイム（NOS_PROVIDER_PROCESS を提供するもの）だけ");
  if (ctx.runsInProcess())
    buildUnwind(ctx);
  scanRelocations(ctx);
  if (errorCount())
    return;
  mergeSections(ctx);
  // UEFI の PE32+ は、ヘッダーをアドレス 0 のページに置く。
  ImageLayout layout =
      layoutImage(ctx, ctx.arg.kind == OutputKind::Uefi ? 0x1000 : 0);
  std::optional<uint64_t> entry =
      ctx.arg.entry.empty() ? std::optional<uint64_t>(0) : entryAddress(ctx);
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
