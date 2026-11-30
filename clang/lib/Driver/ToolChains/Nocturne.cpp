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

  // -r（部分リンク）と -e はリンクの入力の引数としてそのまま渡り、nos-link
  // は --kind=object と --entry として受ける。-shared はライブラリー（.NLIB）
  // で、エントリーポイントを持たない：init と fini は中核のライブラリーが
  // イメージの表から走らせる。エントリーポイントを持つライブラリーは
  // プロセスのランタイム（中核のライブラリー）だけで、それは -e で指す。
  // プログラムのエントリーポイントは crt1.o の _start。
  if (!Relocatable) {
    CmdArgs.push_back(Library ? "--kind=library" : "--kind=program");
    if (!Library && !Args.hasArg(options::OPT_e))
      CmdArgs.push_back("--entry=_start");
    if (Args.hasArg(options::OPT_s))
      CmdArgs.push_back("--strip");
  }

  assert((Output.isFilename() || Output.isNothing()) && "Invalid output.");
  if (Output.isFilename()) {
    CmdArgs.push_back("-o");
    CmdArgs.push_back(Output.getFilename());
  }

  if (!NoStartFiles && !Library)
    CmdArgs.push_back(Args.MakeArgString(TC.GetFilePath("crt1.o")));

  Args.addAllArgs(CmdArgs, {options::OPT_L, options::OPT_u});
  TC.AddFilePathLibArgs(Args, CmdArgs);
  AddLinkerInputs(TC, Inputs, Args, CmdArgs, JA);

  if (!NoDefaultLibs) {
    // C++ のランタイム（cxx.NLIB。libc++、libc++abi、libunwind をまとめた共有
    // ライブラリーで、プロセスに一つ）。アンワインダーはこの中にだけあるので、
    // C のリンクでも --unwindlib=libunwind を書けば入力にする。
    const Arg *Unwind = Args.getLastArg(options::OPT_unwindlib_EQ);
    if (TC.ShouldLinkCXXStdlib(Args))
      TC.AddCXXStdlibLibArgs(Args, CmdArgs);
    else if (Unwind && TC.GetUnwindLibType(Args) == ToolChain::UNW_CompilerRT)
      CmdArgs.push_back(Args.MakeArgString(TC.GetFilePath("cxx.NLIB")));
    // 中核のライブラリー core.NLIB（ISO C の nocturne.c とネイティブの API の
    // nocturne.core）は、どのイメージもリンクの入力にし、使う名前をインポート
    // する。libc.a は、ライブラリーのほかのプログラムが静的に結ぶもの（gfx、
    // BearSSL、Web エンジンなど）のアーカイブで、使うメンバーだけが入る。
    if (!Args.hasArg(options::OPT_nolibc)) {
      CmdArgs.push_back(Args.MakeArgString(TC.GetFilePath("core.NLIB")));
      CmdArgs.push_back("-lc");
    }
    // コンパイラーのランタイムは最後（C ライブラリーも呼ぶ）。アーカイブで、
    // 使うメンバーだけがイメージに入る。GetRuntimeLibType は --rtlib= の名前を
    // 確かめる（compiler-rt だけ）。
    TC.GetRuntimeLibType(Args);
    CmdArgs.push_back(TC.getCompilerRTArgString(Args, "builtins"));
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
    if (Name == "none")
      return ToolChain::UNW_None;
    if (Name != "libunwind" && Name != "platform")
      getDriver().Diag(diag::err_drv_invalid_unwindlib_name)
          << A->getAsString(Args);
  }
  return ToolChain::UNW_CompilerRT;
}

void Nocturne::AddCXXStdlibLibArgs(const ArgList &Args,
                                   ArgStringList &CmdArgs) const {
  // -stdlib= の名前を確かめる（libc++ だけ）。
  GetCXXStdlibType(Args);
  CmdArgs.push_back(Args.MakeArgString(GetFilePath("cxx.NLIB")));
  // 実験の機能（libc++experimental.a）はプロセスの状態を持たず、アーカイブの
  // まま使うイメージに入る。
  if (Args.hasArg(options::OPT_fexperimental_library))
    CmdArgs.push_back("-lc++experimental");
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

// 契約の最低の版（docs/contract.md の -mnocturne-minimum）は cc1 の Sema が読む。
// C と C++ のインラインアセンブリーは、オペランドを「書き込む先、読む元」の順に
// 書く（docs/nocturne-native-abi.md の §0「アセンブリーの書き方」）。-masm= を
// 渡せば、その方言になる（Clang.cpp が -inline-asm= にする）。
void Nocturne::addClangTargetOptions(const ArgList &DriverArgs,
                                     ArgStringList &CC1Args, BoundArch,
                                     Action::OffloadKind) const {
  DriverArgs.addAllArgs(CC1Args, {options::OPT_mnocturne_minimum_EQ});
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
