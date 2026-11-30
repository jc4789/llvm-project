//===- Driver.cpp -----------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Config.h"
#include "InputFiles.h"
#include "MarkLive.h"
#include "Partial.h"
#include "Symbols.h"
#include "Uefi.h"
#include "Writer.h"
#include "lld/Common/Args.h"
#include "lld/Common/CommonLinkerContext.h"
#include "lld/Common/Driver.h"
#include "lld/Common/ErrorHandler.h"
#include "lld/Common/Memory.h"
#include "lld/Common/Version.h"
#include "llvm/Option/Arg.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Option/OptTable.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"

using namespace llvm;
using namespace llvm::opt;

namespace lld::nos {

Ctx ctx;

Ctx::Ctx() = default;
Ctx::~Ctx() = default;

void Ctx::reset() {
  arg = Config();
  objectFiles.clear();
  libraryFiles.clear();
  attachedFiles.clear();
  symtab.reset();
}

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

static constexpr opt::OptTable::Info optInfo[] = {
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
      : opt::GenericOptTable(OptionStrTable, OptionPrefixesTable, optInfo) {}

  opt::InputArgList parse(ArrayRef<const char *> argv) {
    unsigned missingIndex = 0;
    unsigned missingCount = 0;
    opt::InputArgList args = this->ParseArgs(argv, missingIndex, missingCount);
    if (missingCount)
      error(Twine(args.getArgString(missingIndex)) + ": missing argument");
    for (auto *arg : args.filtered(OPT_UNKNOWN))
      error("unknown argument: " + arg->getAsString(args));
    return args;
  }
};

bool parseOutputKind(StringRef s, OutputKind &out) {
  if (s == "program") {
    out = OutputKind::Program;
    return true;
  }
  if (s == "library") {
    out = OutputKind::Library;
    return true;
  }
  if (s == "driver") {
    out = OutputKind::Driver;
    return true;
  }
  if (s == "kernel") {
    out = OutputKind::Kernel;
    return true;
  }
  if (s == "object") {
    out = OutputKind::Object;
    return true;
  }
  if (s == "uefi") {
    out = OutputKind::Uefi;
    return true;
  }
  return false;
}

void linkerMain(ArrayRef<const char *> argsArr) {
  NosOptTable parser;
  opt::InputArgList args = parser.parse(argsArr.slice(1));
  if (errorCount() > 0)
    return;

  if (args.hasArg(OPT_help)) {
    parser.printHelp(lld::outs(),
                     (Twine(argsArr[0]) +
                      " --out=<path> --kind=<kind> [options] <inputs...>")
                         .str()
                         .c_str(),
                     "Nocturne .NOS linker (nos-link)");
    return;
  }

  if (args.hasArg(OPT_version)) {
    lld::outs() << getLLDVersion() << "\n";
    return;
  }

  ctx.arg.outFile = args.getLastArgValue(OPT_out);
  if (ctx.arg.outFile.empty()) {
    error("missing required option --out=<path>");
    return;
  }

  if (const opt::Arg *kindArg = args.getLastArg(OPT_kind)) {
    ctx.arg.hasKind = true;
    if (!parseOutputKind(kindArg->getValue(), ctx.arg.kind)) {
      error("invalid --kind='" + StringRef(kindArg->getValue()) +
            "' (expected program, library, driver, kernel, object, or uefi)");
      return;
    }
  } else {
    ctx.arg.kind = OutputKind::Program;
  }

  ctx.arg.imageName = args.getLastArgValue(OPT_name);
  if (ctx.arg.imageName.empty() && ctx.arg.kind != OutputKind::Object &&
      ctx.arg.kind != OutputKind::Uefi) {
    ctx.arg.imageName = saver().save(sys::path::stem(ctx.arg.outFile));
  }

  ctx.arg.entrySym = args.getLastArgValue(OPT_entry);

  for (const opt::Arg *arg : args.filtered(OPT_attach)) {
    StringRef val = arg->getValue();
    auto [name, filePath] = val.split('=');
    if (name.empty() || filePath.empty()) {
      error("invalid --attach='" + val + "' (expected --attach=<name>=<path>)");
      return;
    }
    ctx.arg.attachSpecs.push_back({name, filePath});
  }

  for (const opt::Arg *arg : args.filtered(OPT_INPUT))
    ctx.arg.inputFiles.push_back(arg->getValue());

  if (ctx.arg.inputFiles.empty()) {
    error("no input files");
    return;
  }

  if (ctx.arg.kind == OutputKind::Program ||
      ctx.arg.kind == OutputKind::Driver ||
      ctx.arg.kind == OutputKind::Kernel ||
      ctx.arg.kind == OutputKind::Uefi) {
    if (ctx.arg.entrySym.empty()) {
      error("missing required option --entry=<symbol>");
      return;
    }
  }

  // Load any --attach=<name>=<path> files.
  for (const auto &[name, filePath] : ctx.arg.attachSpecs) {
    ErrorOr<std::unique_ptr<MemoryBuffer>> mbOrErr =
        MemoryBuffer::getFile(filePath);
    if (std::error_code ec = mbOrErr.getError()) {
      error("cannot open --attach file " + filePath + ": " + ec.message());
      continue;
    }
    std::unique_ptr<MemoryBuffer> &owned =
        *make<std::unique_ptr<MemoryBuffer>>(std::move(*mbOrErr));
    ctx.attachedFiles.push_back({name, filePath, owned->getMemBufferRef()});
  }
  if (errorCount() > 0)
    return;

  // Parse all positional .NOBJ / .NLIB / .NKRN input files.
  for (StringRef path : ctx.arg.inputFiles)
    addInputFile(path);
  if (errorCount() > 0)
    return;

  // Register image-scope symbols and deduplicate NOS_SYM_REPEATABLE.
  ctx.symtab = std::make_unique<SymbolTable>();
  registerObjectSymbols();
  if (errorCount() > 0)
    return;

  // Partial link (--kind=object) merges input .NOBJ files without dead-stripping.
  if (ctx.arg.kind == OutputKind::Object) {
    writePartialObject();
    return;
  }

  // Dead-strip unreachable chunks and resolve imports / undefined symbols.
  markLive();
  if (errorCount() > 0)
    return;

  resolveImportsAndUndefined();
  if (errorCount() > 0)
    return;

  if (ctx.arg.kind == OutputKind::Uefi) {
    writeUefiImage();
    return;
  }

  writeNosImage();
}

} // namespace

bool link(ArrayRef<const char *> args, raw_ostream &stdoutOS,
          raw_ostream &stderrOS, bool exitEarly, bool disableOutput) {
  auto *context = new CommonLinkerContext;
  context->e.initialize(stdoutOS, stderrOS, exitEarly, disableOutput);
  context->e.cleanupCallback = []() { ctx.reset(); };
  context->e.logName = args::getFilenameWithoutExe(args[0]);

  linkerMain(args);
  return errorCount() == 0;
}

} // namespace lld::nos
