//===--- Nocturne.cpp - Nocturne OS ToolChain Implementation ----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Nocturne.h"
#include "clang/Driver/CommonArgs.h"
#include "clang/Driver/Compilation.h"
#include "clang/Driver/Driver.h"
#include "clang/Options/Options.h"
#include "llvm/ADT/Twine.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Support/Path.h"

using namespace clang::driver;
using namespace clang::driver::toolchains;
using namespace clang;
using namespace llvm::opt;

void tools::nocturne::Linker::ConstructJob(Compilation &C, const JobAction &JA,
                                           const InputInfo &Output,
                                           const InputInfoList &Inputs,
                                           const ArgList &Args,
                                           const char *LinkingOutput) const {
  const ToolChain &TC = getToolChain();
  const Driver &D = TC.getDriver();
  ArgStringList CmdArgs;

  // イメージは全部 PIE で、自分の中で名前を解決する（.NOS、common/nos.h）。
  // 位置に依るプログラム、動的なシンボル、リンカースクリプト、LTO は無い。
  for (Arg *A : Args.filtered(options::OPT_no_pie, options::OPT_nopie,
                              options::OPT_rdynamic, options::OPT_T_Group,
                              options::OPT_t))
    D.Diag(diag::err_drv_unsupported_opt_for_target)
        << A->getAsString(Args) << TC.getTripleString();
  if (TC.getLTOMode(Args) != LTOK_None)
    D.Diag(diag::err_drv_unsupported_opt_for_target)
        << "-flto" << TC.getTripleString();
  Args.ClaimAllArgs(options::OPT_pie);
  Args.ClaimAllArgs(options::OPT_static_pie);
  Args.ClaimAllArgs(options::OPT_static);

  const bool Relocatable = Args.hasArg(options::OPT_r);
  const bool Library = Args.hasArg(options::OPT_shared);
  const bool NoStdLib = Relocatable || Args.hasArg(options::OPT_nostdlib);
  const bool NoStartFiles = NoStdLib || Args.hasArg(options::OPT_nostartfiles);
  const bool NoDefaultLibs =
      NoStdLib || Args.hasArg(options::OPT_nodefaultlibs);

  // Inspect explicit -Wl, / -Xlinker flags so we don't duplicate --kind=,
  // --name=, or --entry= when the user passes them directly.
  StringRef ExplicitKind;
  bool HasExplicitName = false;
  bool HasExplicitEntry = false;
  auto InspectLinkerArg = [&](StringRef Val) {
    if (Val.consume_front("--kind="))
      ExplicitKind = Val;
    else if (Val.starts_with("--name="))
      HasExplicitName = true;
    else if (Val.starts_with("--entry="))
      HasExplicitEntry = true;
  };
  for (const InputInfo &II : Inputs) {
    if (II.isFilename() || II.isNothing())
      continue;
    const Arg &A = II.getInputArg();
    if (A.getOption().matches(options::OPT_Wl_COMMA)) {
      for (const char *Val : A.getValues())
        InspectLinkerArg(Val);
    } else if (A.getOption().matches(options::OPT_Xlinker)) {
      InspectLinkerArg(A.getValue());
    }
  }

  // docs/nos.md §6: nos-link accepts --out=, --kind=program|library|driver|
  // kernel|object|uefi, --name=, --entry=, and direct .NOBJ / .NLIB inputs.
  assert((Output.isFilename() || Output.isNothing()) && "Invalid output.");
  if (Output.isFilename())
    CmdArgs.push_back(
        Args.MakeArgString(llvm::Twine("--out=") + Output.getFilename()));

  if (ExplicitKind.empty()) {
    if (Relocatable)
      CmdArgs.push_back("--kind=object");
    else if (Library)
      CmdArgs.push_back("--kind=library");
    else
      CmdArgs.push_back("--kind=program");
  }

  const bool IsObject = Relocatable || ExplicitKind == "object";
  const bool IsProgram =
      !Relocatable && !Library &&
      (ExplicitKind.empty() || ExplicitKind == "program");

  if (!IsObject && !HasExplicitName && Output.isFilename()) {
    StringRef Name = llvm::sys::path::stem(Output.getFilename());
    if (!Name.empty())
      CmdArgs.push_back(Args.MakeArgString(llvm::Twine("--name=") + Name));
  }

  if (const Arg *A = Args.getLastArg(options::OPT_e)) {
    CmdArgs.push_back(Args.MakeArgString(llvm::Twine("--entry=") + A->getValue()));
  } else if (IsProgram && !HasExplicitEntry) {
    CmdArgs.push_back("--entry=_start");
  }
  Args.ClaimAllArgs(options::OPT_e);
  Args.ClaimAllArgs(options::OPT_r);
  Args.ClaimAllArgs(options::OPT_s);

  if (!NoStartFiles && IsProgram)
    CmdArgs.push_back(Args.MakeArgString(TC.GetFilePath("crt1.NOBJ")));

  for (const InputInfo &II : Inputs) {
    if (II.isFilename()) {
      CmdArgs.push_back(II.getFilename());
      continue;
    }
    if (II.isNothing())
      continue;
    const Arg &A = II.getInputArg();
    if (A.getOption().matches(options::OPT_r) ||
        A.getOption().matches(options::OPT_e))
      continue;
    if (A.getOption().matches(options::OPT_Z_reserved_lib_stdcxx))
      TC.AddCXXStdlibLibArgs(Args, CmdArgs);
    else
      A.renderAsInput(Args, CmdArgs);
  }

  if (!NoDefaultLibs) {
    // C++ のランタイム（cxx.NLIB。libc++ と libc++abi をまとめたライブラリー）。
    // 巻き戻しのコードは中核のライブラリー（core.NLIB）にある。
    if (TC.ShouldLinkCXXStdlib(Args))
      TC.AddCXXStdlibLibArgs(Args, CmdArgs);
    // 中核のライブラリー core.NLIB を直接渡す（静的アーカイブ -lc / libc.a は
    // 無い：docs/nos.md §2, §5.5）。
    if (!Args.hasArg(options::OPT_nolibc))
      CmdArgs.push_back(Args.MakeArgString(TC.GetFilePath("core.NLIB")));
    // コンパイラーのランタイム（clang_rt.builtins.NOBJ。複数翻訳単位の .NOBJ
    // で、使った塊だけがイメージに入る：docs/nos.md §5.5）。
    TC.GetRuntimeLibType(Args);
    CmdArgs.push_back(
        TC.getCompilerRTArgString(Args, "builtins", ToolChain::FT_Object));
  }
  Args.ClaimAllArgs(options::OPT_stdlib_EQ);

  const char *Exec = Args.MakeArgString(TC.GetLinkerPath());
  C.addCommand(std::make_unique<Command>(JA, *this,
                                         ResponseFileSupport::AtFileCurCP(),
                                         Exec, CmdArgs, Inputs, Output));
}

Nocturne::Nocturne(const Driver &D, const llvm::Triple &Triple,
                   const ArgList &Args)
    : ToolChain(D, Triple, Args) {
  getProgramPaths().push_back(getDriver().Dir);
  SmallString<128> Lib(computeSysRoot());
  llvm::sys::path::append(Lib, "Lib");
  getFilePaths().push_back(std::string(Lib));
  if (getDriver().SysRoot.empty())
    getFilePaths().push_back("C:\\Nocturne\\Libraries");
}

std::string Nocturne::computeSysRoot() const {
  if (!getDriver().SysRoot.empty())
    return getDriver().SysRoot;
  return "C:\\Nocturne\\SDK";
}

Tool *Nocturne::buildLinker() const {
  return new tools::nocturne::Linker(*this);
}

ToolChain::RuntimeLibType
Nocturne::GetRuntimeLibType(const ArgList &Args) const {
  if (const Arg *A = Args.getLastArg(options::OPT_rtlib_EQ)) {
    StringRef Name = A->getValue();
    if (Name != "compiler-rt" && Name != "platform")
      getDriver().Diag(diag::err_drv_invalid_rtlib_name)
          << A->getAsString(Args);
  }
  return ToolChain::RLT_CompilerRT;
}

ToolChain::UnwindLibType Nocturne::GetUnwindLibType(const ArgList &Args) const {
  if (const Arg *A = Args.getLastArg(options::OPT_unwindlib_EQ)) {
    StringRef Name = A->getValue();
    if (Name != "none")
      getDriver().Diag(diag::err_drv_invalid_unwindlib_name)
          << A->getAsString(Args);
  }
  return ToolChain::UNW_None;
}

void Nocturne::AddCXXStdlibLibArgs(const ArgList &Args,
                                   ArgStringList &CmdArgs) const {
  // -stdlib= の名前を確かめる（libc++ だけ）。
  GetCXXStdlibType(Args);
  CmdArgs.push_back(Args.MakeArgString(GetFilePath("cxx.NLIB")));
}

ToolChain::CXXStdlibType Nocturne::GetCXXStdlibType(const ArgList &Args) const {
  if (const Arg *A = Args.getLastArg(options::OPT_stdlib_EQ)) {
    StringRef Name = A->getValue();
    if (Name != "libc++" && Name != "platform")
      getDriver().Diag(diag::err_drv_invalid_stdlib_name)
          << A->getAsString(Args);
  }
  return ToolChain::CST_Libcxx;
}

void Nocturne::AddClangSystemIncludeArgs(const ArgList &DriverArgs,
                                         ArgStringList &CC1Args) const {
  if (DriverArgs.hasArg(options::OPT_nostdinc))
    return;

  if (!DriverArgs.hasArg(options::OPT_nobuiltininc)) {
    SmallString<128> P(getDriver().ResourceDir);
    llvm::sys::path::append(P, "include");
    addSystemInclude(DriverArgs, CC1Args, P);
  }

  if (DriverArgs.hasArg(options::OPT_nostdlibinc))
    return;

  SmallString<128> P(computeSysRoot());
  llvm::sys::path::append(P, "Include");
  addSystemInclude(DriverArgs, CC1Args, P);
}

// C と C++ のインラインアセンブリーは、オペランドを「書き込む先、読む元」の順に
// 書く（docs/nocturne-native-abi.md の §0「アセンブリーの書き方」）。-masm= を
// 渡せば、その方言になる（Clang.cpp が -inline-asm= にする）。
void Nocturne::addClangTargetOptions(const ArgList &DriverArgs,
                                     ArgStringList &CC1Args, BoundArch,
                                     Action::OffloadKind) const {
  if (!DriverArgs.hasArg(options::OPT_masm_EQ))
    CC1Args.push_back("-inline-asm=intel");
}

void Nocturne::AddClangCXXStdlibIncludeArgs(const ArgList &DriverArgs,
                                            ArgStringList &CC1Args) const {
  if (DriverArgs.hasArg(options::OPT_nostdinc, options::OPT_nostdlibinc,
                        options::OPT_nostdincxx))
    return;

  // -stdlib= の名前を確かめる（libc++ だけで、ほかはエラー）。
  GetCXXStdlibType(DriverArgs);
  SmallString<128> P(computeSysRoot());
  llvm::sys::path::append(P, "Include", "c++", "v1");
  addSystemInclude(DriverArgs, CC1Args, P);
}
