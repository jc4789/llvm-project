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
#include <string>

namespace clang {
namespace driver {
namespace tools {
namespace nocturne {

// Nocturne のプログラム・ライブラリー・ドライバー・カーネル・UEFI ブートローダーは
// すべて nos-link（lld/NOS）がリンクする（docs/nos.md §6）。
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

// Nocturne OS ツールチェーン（docs/nocturne-clang-cli.md、docs/nos.md）。
// OS ビルド（--sdk=none）とプログラムビルド（--sdk=<パス> の user 環境）を
// 完全に分離し、UNIX/GNU 由来のドライバーフラグを持たない。
class LLVM_LIBRARY_VISIBILITY Nocturne final : public ToolChain {
public:
  enum class EmitKind {
    Object,
    MergedObject,
    Assembly,
    Preprocess,
    SyntaxOnly,
    IR,
    Bitcode,
    ModuleInterface,
    PCH,
    Program,
    Library,
    Driver,
    Kernel,
    UEFI,
  };

  enum class Environment {
    User,
    Freestanding,
    Kernel,
    UEFI,
  };

  enum class TLSModel {
    Direct,
    Indexed,
    Disabled,
  };

  enum class StackProtectorMode {
    None,
    Basic,
    Strong,
    All,
  };

  Nocturne(const Driver &D, const llvm::Triple &Triple,
           const llvm::opt::ArgList &Args);

  bool HasNativeLLVMSupport() const override { return true; }
  bool IsMathErrnoDefault() const override { return false; }

  // すべての .NOS イメージはベース 0 の位置独立コード（CODE にリロケーション無し）。
  // TLS 方式は PIE の有無ではなく --tls-model=（direct / indexed）で明示決定する。
  bool isPICDefault() const override { return true; }
  bool isPIEDefault(const llvm::opt::ArgList &Args) const override {
    return false;
  }
  bool isPICDefaultForced() const override { return true; }

  RuntimeLibType
  GetRuntimeLibType(const llvm::opt::ArgList &Args) const override {
    return ToolChain::RLT_CompilerRT;
  }
  UnwindLibType GetUnwindLibType(const llvm::opt::ArgList &Args) const override {
    return ToolChain::UNW_None;
  }
  CXXStdlibType GetCXXStdlibType(const llvm::opt::ArgList &Args) const override {
    return ToolChain::CST_Libcxx;
  }
  RTTIMode getRTTIMode() const override {
    return RTTIEnabled ? RM_Enabled : RM_Disabled;
  }
  UnwindTableLevel
  getDefaultUnwindTableLevel(const llvm::opt::ArgList &Args) const override {
    return UnwindEnabled ? UnwindTableLevel::Synchronous
                         : UnwindTableLevel::None;
  }

  void AddCXXStdlibLibArgs(const llvm::opt::ArgList &Args,
                           llvm::opt::ArgStringList &CmdArgs) const override;

  const char *getDefaultLinker() const override { return "nos-link"; }
  std::string getThreadModel() const override { return "nocturne"; }
  bool isThreadModelSupported(const StringRef Model) const override {
    return Model == "nocturne";
  }

  std::string computeSysRoot() const override { return SDKPath; }

  llvm::opt::DerivedArgList *
  TranslateArgs(const llvm::opt::DerivedArgList &Args, BoundArch BA,
                Action::OffloadKind DeviceOffloadKind) const override;

  void
  AddClangSystemIncludeArgs(const llvm::opt::ArgList &DriverArgs,
                            llvm::opt::ArgStringList &CC1Args) const override;
  void AddClangCXXStdlibIncludeArgs(
      const llvm::opt::ArgList &DriverArgs,
      llvm::opt::ArgStringList &CC1Args) const override;
  void addClangTargetOptions(const llvm::opt::ArgList &DriverArgs,
                             llvm::opt::ArgStringList &CC1Args, BoundArch BA,
                             Action::OffloadKind DeviceOffloadKind) const override;

  EmitKind getEmitKind() const { return Emit; }
  Environment getEnvironment() const { return Env; }
  bool isLinkEmit() const;
  StringRef getLinkKindName() const;
  bool shouldAutoLinkSDK() const;
  std::string getSystemLibraryPath(StringRef FileName) const;

protected:
  Tool *buildLinker() const override;

private:
  EmitKind Emit = EmitKind::Program;
  Environment Env = Environment::User;
  TLSModel TLS = TLSModel::Direct;
  StackProtectorMode StackProtector = StackProtectorMode::None;
  std::string SDKPath;
  bool BuiltinIncludesEnabled = true;
  bool SIMDInstructionsEnabled = true;
  bool ShadowStackEnabled = true;
  bool ExceptionsEnabled = true;
  bool RTTIEnabled = true;
  bool UnwindEnabled = true;
};

} // end namespace toolchains
} // end namespace driver
} // end namespace clang

#endif // LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_NOCTURNE_H
