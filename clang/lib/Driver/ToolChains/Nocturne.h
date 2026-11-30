//===--- Nocturne.h - Nocturne OS ToolChain Implementation ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_NOCTURNE_H
#define LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_NOCTURNE_H

#include "clang/Driver/Tool.h"
#include "clang/Driver/ToolChain.h"

namespace clang {
namespace driver {
namespace tools {
namespace nocturne {

// Nocturne のプログラムとライブラリーは .NOS のイメージ（Nocturne の
// common/nos.h）で、nos-link（lld/NOS）が直接書く。イメージはベース 0 で
// リンクする PIE で、マップする側がベースを選ぶ。リンカースクリプトと変換は
// 無い。
class LLVM_LIBRARY_VISIBILITY Linker final : public Tool {
public:
  Linker(const ToolChain &TC) : Tool("nocturne::Linker", "nos-link", TC) {}

  bool hasIntegratedCPP() const override { return false; }
  bool isLinkJob() const override { return true; }

  void ConstructJob(Compilation &C, const JobAction &JA,
                    const InputInfo &Output, const InputInfoList &Inputs,
                    const llvm::opt::ArgList &TCArgs,
                    const char *LinkingOutput) const override;
};

} // end namespace nocturne
} // end namespace tools

namespace toolchains {

// SDK（sysroot。--sysroot が無ければ C:\Nocturne\SDK）は、C と C++ の
// ライブラリーのヘッダーを Include に、リンクの入力（.NOBJ / .NLIB）を
// Lib に持つ。C++ のランタイムはライブラリー cxx.NLIB（libc++、libc++abi）、
// 例外の巻き戻しは .NOS 固有の表（NOS_TABLE_UNWIND）と core.NLIB を使う。
class LLVM_LIBRARY_VISIBILITY Nocturne final : public ToolChain {
public:
  Nocturne(const Driver &D, const llvm::Triple &Triple,
           const llvm::opt::ArgList &Args);

  bool HasNativeLLVMSupport() const override { return true; }
  bool IsMathErrnoDefault() const override { return false; }
  // すべての .NOS イメージはベース 0 の位置独立コード（CODE にリロケーション無し）。
  // --kind=library はライブラリー用の GSBASE TLS（PIC）、それ以外はプログラム用の
  // FSBASE TLS（PIE）を使う（docs/nos.md §3.6, docs/nocturne-native-abi.md §0）。
  bool isPICDefault() const override { return true; }
  bool isPIEDefault(const llvm::opt::ArgList &Args) const override;
  bool isPICDefaultForced() const override { return false; }

  // コンパイラーのランタイムは compiler-rt（clang_rt.builtins.NOBJ）、
  // 巻き戻しは .NOS 固有（unwindlib は none だけ）、C++ の標準ライブラリーは
  // libc++（cxx.NLIB）だけ。ほかの名前はエラー。
  RuntimeLibType
  GetRuntimeLibType(const llvm::opt::ArgList &Args) const override;
  UnwindLibType GetUnwindLibType(const llvm::opt::ArgList &Args) const override;
  CXXStdlibType GetCXXStdlibType(const llvm::opt::ArgList &Args) const override;
  void AddCXXStdlibLibArgs(const llvm::opt::ArgList &Args,
                           llvm::opt::ArgStringList &CmdArgs) const override;
  // スタックを巻き戻すのは C++ の例外だけで、巻き戻すコードには
  // -fexceptions が表を作る。
  UnwindTableLevel
  getDefaultUnwindTableLevel(const llvm::opt::ArgList &Args) const override {
    return UnwindTableLevel::None;
  }
  const char *getDefaultLinker() const override { return "nos-link"; }
  // プログラムは Nocturne のスレッド（thread_create）で動き、モデルはこれ
  // 一つ：コードは複数のスレッドを前提に組む。
  std::string getThreadModel() const override { return "nocturne"; }
  bool isThreadModelSupported(const StringRef Model) const override {
    return Model == "nocturne";
  }

  std::string computeSysRoot() const override;

  void
  AddClangSystemIncludeArgs(const llvm::opt::ArgList &DriverArgs,
                            llvm::opt::ArgStringList &CC1Args) const override;
  void AddClangCXXStdlibIncludeArgs(
      const llvm::opt::ArgList &DriverArgs,
      llvm::opt::ArgStringList &CC1Args) const override;
  void addClangTargetOptions(const llvm::opt::ArgList &DriverArgs,
                             llvm::opt::ArgStringList &CC1Args, BoundArch BA,
                             Action::OffloadKind DeviceOffloadKind) const override;

protected:
  Tool *buildLinker() const override;
};

} // end namespace toolchains
} // end namespace driver
} // end namespace clang

#endif // LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_NOCTURNE_H
