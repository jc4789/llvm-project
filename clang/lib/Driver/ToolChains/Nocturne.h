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

#include "clang/Basic/DiagnosticOptions.h"
#include "clang/Driver/Driver.h"
#include "clang/Driver/Tool.h"
#include "clang/Driver/ToolChain.h"
#include "llvm/Support/Path.h"
#include <optional>
#include <string>
#include <vector>

namespace clang {
namespace driver {
namespace tools {
namespace nocturne {

/// プログラム、ライブラリー、ドライバー、カーネル、UEFI のアプリケーション、
/// まとめたオブジェクトは、全部 nos-link がリンクする（docs/nos.md の 6 章）。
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

/// Nocturne のコンパイラー（docs/nocturne-tsuki-cli.md）。既定の対象が Nocturne
/// の clang は、この引数だけを受け、OS 本体のビルド（--sdk=none）とプログラムの
/// ビルド（SDK の user 環境）を分ける。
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

  enum class Environment { User, Freestanding, Kernel, UEFI };
  enum class TLSModel { Direct, Indexed, Disabled };
  enum class FramePointerMode { None, NonLeaf, All };

  Nocturne(const Driver &D, const llvm::Triple &Triple,
           const llvm::opt::ArgList &Args);

  /// Nocturne のコンパイラーの対象：既定の対象 DefaultTriple の、
  /// --architecture= のアーキテクチャーの物（2.2）。
  static llvm::Triple computeTargetTriple(const Driver &D,
                                          StringRef DefaultTriple,
                                          const llvm::opt::ArgList &Args);

  /// このコンパイラーが組めるアーキテクチャーの名前（docs/nos.md の 3.11）。
  static SmallVector<StringRef, 4>
  buildableArchitectures(const llvm::Triple &Target);

  /// Nocturne の入力の型：リンクの入力は .NOBJ・.NLIB・.NKRN、ほかは
  /// --language= か拡張子（2.2）。全部の入力は完全パス（1 章）。
  void buildInputs(const llvm::opt::DerivedArgList &Args,
                   InputList &Inputs) const;

  /// ドライバーが段を決める引数（-o、段の旗、-###、-v、-fmodule-output=）を
  /// Args に足す。途中の生成物を残すなら true。
  bool addDriverArgs(llvm::opt::DerivedArgList &Args) const;

  /// --print= の項目を標準出力に書く。
  void printQuery(StringRef Item) const;

  /// Nocturne の形式の拡張子（docs/nos.md の 2 章）。無ければ nullptr。
  static const char *getFileSuffix(types::ID Type);

  /// パス Path の書き方：ドライブ文字で始まるパスは Nocturne の書き方、ほかは
  /// コンパイラーが動く OS の書き方。
  static llvm::sys::path::Style getPathStyle(StringRef Path);

  bool HasNativeLLVMSupport() const override { return true; }
  bool IsMathErrnoDefault() const override { return false; }

  // イメージは全部、位置に依らないコードである。TLS の方式は
  // --tls-model= で決める。
  bool isPICDefault() const override { return true; }
  bool isPIEDefault(const llvm::opt::ArgList &Args) const override {
    return false;
  }
  bool isPICDefaultForced() const override { return true; }

  RuntimeLibType
  GetRuntimeLibType(const llvm::opt::ArgList &Args) const override {
    return ToolChain::RLT_CompilerRT;
  }
  UnwindLibType
  GetUnwindLibType(const llvm::opt::ArgList &Args) const override {
    return ToolChain::UNW_None;
  }
  CXXStdlibType
  GetCXXStdlibType(const llvm::opt::ArgList &Args) const override {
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

  /// 前向きの CFI とシャドウスタックは、ターゲットの決まりとして常に持つ
  /// （docs/nocturne-native-abi.md の §0）。それを切り替える物と、別の形の CFI
  /// を足す物は持たない。
  SanitizerMask
  getSupportedSanitizers(BoundArch BA,
                         Action::OffloadKind DeviceOffloadKind) const override;

  llvm::opt::DerivedArgList *
  TranslateArgs(const llvm::opt::DerivedArgList &Args, BoundArch BA,
                Action::OffloadKind DeviceOffloadKind) const override;

  void
  AddClangSystemIncludeArgs(const llvm::opt::ArgList &DriverArgs,
                            llvm::opt::ArgStringList &CC1Args) const override;
  void AddClangCXXStdlibIncludeArgs(
      const llvm::opt::ArgList &DriverArgs,
      llvm::opt::ArgStringList &CC1Args) const override;
  void
  addClangTargetOptions(const llvm::opt::ArgList &DriverArgs,
                        llvm::opt::ArgStringList &CC1Args, BoundArch BA,
                        Action::OffloadKind DeviceOffloadKind) const override;
  void addClangReportArgs(Compilation &C,
                          llvm::opt::ArgStringList &CC1Args) const override;
  bool finishCompilation(Compilation &C, bool Succeeded) const override;

  EmitKind getEmitKind() const { return Emit; }
  bool isLinkEmit() const;
  /// イメージの名前：--name= か、リンクの出力では --out= のファイル名の幹。
  std::optional<std::string> getImageName(const llvm::opt::ArgList &Args) const;
  /// SDK の隣の Libraries の .NLIB を自動でリンクするか。
  bool shouldAutoLinkSDK() const;
  /// SDK の隣の Libraries の FileName の完全パス（2.2）。
  std::string getSDKLibraryPath(StringRef FileName) const;
  /// --lto= の型。リンクしない出力では LTOK_None。
  LTOKind getDefaultLTOMode() const override { return LTOMode; }

protected:
  Tool *buildLinker() const override;

private:
  EmitKind Emit = EmitKind::Program;
  Environment Env = Environment::User;
  bool DryRun = false;
  bool Verbose = false;
  bool KeepTemps = false;
  TLSModel TLS = TLSModel::Direct;
  FramePointerMode FramePointer = FramePointerMode::None;
  /// --stack-protector= のドライバーの旗（none は 0）。
  unsigned StackProtectorOption = 0;
  /// --optimize= の -O の値。
  StringRef OptimizeLevel = "0";
  bool DebugTables = false;
  LTOKind LTOMode = LTOK_None;
  std::string SDKPath;
  bool BuiltinIncludesEnabled = true;
  /// --implementation=yes：翻訳単位が C と C++ の実装に属す。
  bool Implementation = false;
  bool SIMDInstructionsEnabled = true;
  bool ExceptionsEnabled = true;
  bool RTTIEnabled = true;
  /// --builtin-functions=no：C の標準ライブラリーの関数を実装する翻訳単位。
  bool BuiltinFunctions = true;
  bool UnwindEnabled = true;
  bool UndefinedSanitizer = false;
  DiagnosticOptions::TextDiagnosticFormat DiagnosticsFormat =
      DiagnosticOptions::Clang;
  bool DepsSystem = true;
  bool DepsMisses = true;
  StringRef DepsModules = "direct";

  /// cc1 の各ジョブが書く報告の部分のファイル（finishCompilation がまとめる）。
  mutable std::vector<std::string> DepsFragments;
  mutable std::vector<std::string> DiagnosticsFragments;
};

} // end namespace toolchains
} // end namespace driver
} // end namespace clang

#endif // LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_NOCTURNE_H
