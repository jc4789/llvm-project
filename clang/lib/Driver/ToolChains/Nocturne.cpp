//===--- Nocturne.cpp - Nocturne OS ToolChain Implementation ----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Nocturne.h"
#include "clang/Driver/Action.h"
#include "clang/Driver/CommonArgs.h"
#include "clang/Driver/Compilation.h"
#include "clang/Driver/Driver.h"
#include "clang/Driver/Types.h"
#include "clang/Options/Options.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/ADT/Twine.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Support/Path.h"
#include <optional>

using namespace clang::driver;
using namespace clang::driver::toolchains;
using namespace clang;
using namespace llvm::opt;

namespace {

static std::optional<bool> parseYesNo(const Driver &D, const ArgList &Args,
                                      const Arg *A) {
  StringRef V = A->getValue();
  if (V == "yes")
    return true;
  if (V == "no")
    return false;
  D.Diag(diag::err_drv_invalid_value) << A->getSpelling() << V;
  return std::nullopt;
}

static void checkNoDuplicate(const Driver &D, const ArgList &Args,
                             OptSpecifier Id) {
  unsigned Count = 0;
  const Arg *First = nullptr;
  for (const Arg *A : Args.filtered(Id)) {
    if (++Count == 1)
      First = A;
  }
  if (Count > 1 && First)
    D.Diag(diag::err_drv_nocturne_duplicate_option) << First->getSpelling();
}

static StringRef envName(Nocturne::Environment E) {
  switch (E) {
  case Nocturne::Environment::User:
    return "user";
  case Nocturne::Environment::Freestanding:
    return "freestanding";
  case Nocturne::Environment::Kernel:
    return "kernel";
  case Nocturne::Environment::UEFI:
    return "uefi";
  }
  llvm_unreachable("unhandled Nocturne::Environment");
}

static StringRef emitName(Nocturne::EmitKind K) {
  switch (K) {
  case Nocturne::EmitKind::Object:
    return "object";
  case Nocturne::EmitKind::MergedObject:
    return "merged-object";
  case Nocturne::EmitKind::Assembly:
    return "assembly";
  case Nocturne::EmitKind::Preprocess:
    return "preprocess";
  case Nocturne::EmitKind::SyntaxOnly:
    return "syntax-only";
  case Nocturne::EmitKind::IR:
    return "ir";
  case Nocturne::EmitKind::Bitcode:
    return "bitcode";
  case Nocturne::EmitKind::ModuleInterface:
    return "module-interface";
  case Nocturne::EmitKind::PCH:
    return "pch";
  case Nocturne::EmitKind::Program:
    return "program";
  case Nocturne::EmitKind::Library:
    return "library";
  case Nocturne::EmitKind::Driver:
    return "driver";
  case Nocturne::EmitKind::Kernel:
    return "kernel";
  case Nocturne::EmitKind::UEFI:
    return "uefi";
  }
  llvm_unreachable("unhandled Nocturne::EmitKind");
}

static bool actionHasCXXInput(const Action *A) {
  if (!A)
    return false;
  if (types::isCXX(A->getType()))
    return true;
  for (const Action *In : A->getInputs())
    if (actionHasCXXInput(In))
      return true;
  return false;
}

// --frame-pointer= の既定を non-leaf にする最適化の水準（最適化なしと、
// デバッグ向けの -Og）。docs/nocturne-clang-cli.md の 2.4。
static bool optimizesForDebugging(const ArgList &Args) {
  const Arg *A = Args.getLastArg(options::OPT_O_Group);
  if (!A || A->getOption().matches(options::OPT_O0))
    return true;
  return A->getOption().matches(options::OPT_O) &&
         StringRef(A->getValue()) == "g";
}

// スタック保護のカナリアの、GSBASE からの位置（docs/nocturne-native-abi.md の
// §0）。UEFI のファームウェアの下の GSBASE には、Nocturne の欄が無い。
static std::optional<StringRef> canaryOffset(Nocturne::Environment E) {
  switch (E) {
  case Nocturne::Environment::User:
  case Nocturne::Environment::Freestanding:
    return StringRef("-8");
  case Nocturne::Environment::Kernel:
    return StringRef("8");
  case Nocturne::Environment::UEFI:
    return std::nullopt;
  }
  llvm_unreachable("unhandled Nocturne::Environment");
}

static void appendSDKSubpath(SmallVectorImpl<char> &Path, StringRef Sub) {
  llvm::sys::path::Style Style =
      StringRef(Path.data(), Path.size()).contains('\\')
          ? llvm::sys::path::Style::windows
          : llvm::sys::path::Style::native;
  llvm::sys::path::append(Path, Style, Sub);
}

} // namespace

void tools::nocturne::Linker::ConstructJob(Compilation &C, const JobAction &JA,
                                           const InputInfo &Output,
                                           const InputInfoList &Inputs,
                                           const ArgList &Args,
                                           const char *LinkingOutput) const {
  const auto &TC = static_cast<const toolchains::Nocturne &>(getToolChain());
  const Driver &D = TC.getDriver();
  ArgStringList CmdArgs;

  const Nocturne::EmitKind Emit = TC.getEmitKind();
  const bool IsProgram = (Emit == Nocturne::EmitKind::Program);

  // docs/nos.md §6: nos-link accepts strictly --out=, --kind=, --name=,
  // --entry=, --attach=, and direct .NOBJ / .NLIB / .NKRN inputs.
  assert((Output.isFilename() || Output.isNothing()) && "Invalid output.");
  if (Output.isFilename())
    CmdArgs.push_back(
        Args.MakeArgString(llvm::Twine("--out=") + Output.getFilename()));

  CmdArgs.push_back(
      Args.MakeArgString(llvm::Twine("--kind=") + TC.getLinkKindName()));

  if (std::optional<std::string> Name = TC.getImageName(Args))
    CmdArgs.push_back(Args.MakeArgString(llvm::Twine("--name=") + *Name));

  // プログラムの入口は n_process_entry で、core.NLIB が起動の準備の後に呼ぶ
  // （docs/nocturne-native-abi.md §5、docs/nocturne-clang-cli.md の --entry=）。
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_entry_EQ)) {
    CmdArgs.push_back(
        Args.MakeArgString(llvm::Twine("--entry=") + A->getValue()));
  } else if (IsProgram) {
    CmdArgs.push_back("--entry=n_process_entry");
  }

  for (const Arg *A : Args.filtered(options::OPT_nocturne_attach_EQ)) {
    CmdArgs.push_back(
        Args.MakeArgString(llvm::Twine("--attach=") + A->getValue()));
  }

  bool HasCXXInput = D.CCCIsCXX() || actionHasCXXInput(&JA);
  for (const InputInfo &II : Inputs) {
    if (II.isFilename()) {
      CmdArgs.push_back(II.getFilename());
      continue;
    }
    if (II.isNothing())
      continue;
    const Arg &A = II.getInputArg();
    if (A.getOption().matches(options::OPT_Z_reserved_lib_stdcxx))
      HasCXXInput = true;
  }

  // OS ビルド（--sdk=none）とプログラムビルド（--sdk=<パス> の user 環境）を
  // 完全分離する（docs/nocturne-clang-cli.md §2.2）。
  if (TC.shouldAutoLinkSDK()) {
    if (HasCXXInput)
      TC.AddCXXStdlibLibArgs(Args, CmdArgs);
    CmdArgs.push_back(Args.MakeArgString(TC.getSystemLibraryPath("core.NLIB")));
    CmdArgs.push_back(
        TC.getCompilerRTArgString(Args, "builtins", ToolChain::FT_Object));
  }

  const char *Exec = Args.MakeArgString(TC.GetLinkerPath());
  C.addCommand(std::make_unique<Command>(JA, *this, ResponseFileSupport::None(),
                                         Exec, CmdArgs, Inputs, Output));
}

Nocturne::Nocturne(const Driver &D, const llvm::Triple &Triple,
                   const ArgList &Args)
    : ToolChain(D, Triple, Args) {
  getProgramPaths().push_back(getDriver().Dir);

  // 1. UNIX / GNU / ELF / ABI 破壊ドライバー遺産を全面拒否する
  //    （docs/nocturne-clang-cli.md §1, §4）。
  for (const Arg *A : Args.filtered(
           // ライブラリー・ヘッダー制御の UNIX 遺産
           options::OPT_nostdlib, options::OPT_nostdlibxx,
           options::OPT_nodefaultlibs, options::OPT_nolibc,
           options::OPT_nostartfiles, options::OPT_stdlib_EQ,
           options::OPT_rtlib_EQ, options::OPT_unwindlib_EQ,
           options::OPT_nostdinc, options::OPT_nostdincxx,
           options::OPT_nostdlibinc, options::OPT_nobuiltininc,
           options::OPT__sysroot_EQ, options::OPT__sysroot,
           options::OPT_isysroot, options::OPT_masm_EQ,
           // リンカー・ELF・PIE 遺産
           options::OPT_shared, options::OPT_r, options::OPT_e, options::OPT_s,
           options::OPT_l, options::OPT_L, options::OPT_Wl_COMMA,
           options::OPT_Xlinker, options::OPT_static, options::OPT_static_pie,
           options::OPT_pie, options::OPT_no_pie, options::OPT_nopie,
           options::OPT_rdynamic, options::OPT_T_Group, options::OPT_t,
           options::OPT_fuse_ld_EQ, options::OPT_fpic, options::OPT_fPIC,
           options::OPT_fno_pic, options::OPT_fno_PIC, options::OPT_fpie,
           options::OPT_fPIE, options::OPT_fno_pie, options::OPT_fno_PIE,
           // Nocturne 固有オプションに置き換えた GCC/UNIX フラグ
           options::OPT_mred_zone, options::OPT_mno_red_zone,
           options::OPT_ftlsmodel_EQ, options::OPT_fcf_protection_EQ,
           options::OPT_fstack_protector, options::OPT_fstack_protector_strong,
           options::OPT_fstack_protector_all, options::OPT_fno_stack_protector,
           options::OPT_mstack_protector_guard_EQ,
           options::OPT_mstack_protector_guard_reg_EQ,
           options::OPT_mstack_protector_guard_offset_EQ,
           options::OPT_mstack_protector_guard_symbol_EQ,
           options::OPT_fstack_clash_protection,
           options::OPT_fno_stack_clash_protection,
           options::OPT_fomit_frame_pointer, options::OPT_fno_omit_frame_pointer,
           options::OPT_momit_leaf_frame_pointer,
           options::OPT_mno_omit_leaf_frame_pointer,
           options::OPT_mreserve_frame_pointer_reg,
           options::OPT_mno_reserve_frame_pointer_reg, options::OPT_g_Group,
           options::OPT_fgnuc_version_EQ, options::OPT_fms_extensions,
           options::OPT_fms_compatibility,
           options::OPT_fexceptions, options::OPT_fno_exceptions,
           options::OPT_fcxx_exceptions, options::OPT_fno_cxx_exceptions,
           options::OPT_frtti, options::OPT_fno_rtti,
           options::OPT_funwind_tables, options::OPT_fno_unwind_tables,
           options::OPT_fasynchronous_unwind_tables,
           options::OPT_fno_asynchronous_unwind_tables,
           options::OPT_ffreestanding, options::OPT_fhosted,
           options::OPT_mabi_EQ, options::OPT_mcmodel_EQ, options::OPT_flto,
           options::OPT_flto_EQ, options::OPT_fno_lto,
           // 単一 ABI 破壊フラグ（docs/nocturne-clang-cli.md §4）
           options::OPT_fshort_enums, options::OPT_fpack_struct,
           options::OPT_fpack_struct_EQ, options::OPT_fmax_type_align_EQ,
           options::OPT_fnew_alignment_EQ, options::OPT_fno_sized_deallocation,
           options::OPT_fno_aligned_allocation,
           options::OPT_fno_elide_constructors, options::OPT_fno_char8__t,
           options::OPT_mstack_alignment, options::OPT_fno_strict_aliasing,
           options::OPT_flax_vector_conversions,
           options::OPT_flax_vector_conversions_EQ,
           options::OPT_fwritable_strings)) {
    D.Diag(diag::err_drv_unsupported_opt_for_target)
        << A->getAsString(Args) << getTripleString();
  }

  // 2. 単一値オプションの重複を禁止する（docs/nocturne-clang-cli.md §1）。
  for (options::ID Opt : {
           options::OPT_nocturne_emit_EQ,
           options::OPT_nocturne_out_EQ,
           options::OPT_nocturne_name_EQ,
           options::OPT_nocturne_entry_EQ,
           options::OPT_nocturne_environment_EQ,
           options::OPT_nocturne_sdk_EQ,
           options::OPT_nocturne_builtin_includes_EQ,
           options::OPT_nocturne_tls_model_EQ,
           options::OPT_nocturne_simd_instructions_EQ,
           options::OPT_nocturne_stack_protector_EQ,
           options::OPT_nocturne_exceptions_EQ,
           options::OPT_nocturne_rtti_EQ,
           options::OPT_nocturne_unwind_EQ,
           options::OPT_nocturne_lto_EQ,
           options::OPT_nocturne_frame_pointer_EQ,
           options::OPT_nocturne_debug_EQ,
       }) {
    checkNoDuplicate(D, Args, Opt);
  }

  // 3. --emit= の解析（既定: program）。
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_emit_EQ)) {
    StringRef V = A->getValue();
    std::optional<EmitKind> Parsed =
        llvm::StringSwitch<std::optional<EmitKind>>(V)
            .Case("object", EmitKind::Object)
            .Case("merged-object", EmitKind::MergedObject)
            .Case("assembly", EmitKind::Assembly)
            .Case("preprocess", EmitKind::Preprocess)
            .Case("syntax-only", EmitKind::SyntaxOnly)
            .Case("ir", EmitKind::IR)
            .Case("bitcode", EmitKind::Bitcode)
            .Case("module-interface", EmitKind::ModuleInterface)
            .Case("pch", EmitKind::PCH)
            .Case("program", EmitKind::Program)
            .Case("library", EmitKind::Library)
            .Case("driver", EmitKind::Driver)
            .Case("kernel", EmitKind::Kernel)
            .Case("uefi", EmitKind::UEFI)
            .Default(std::nullopt);
    if (Parsed)
      Emit = *Parsed;
    else
      D.Diag(diag::err_drv_invalid_value) << A->getSpelling() << V;
  } else if (Args.hasArg(options::OPT_E)) {
    Emit = EmitKind::Preprocess;
  } else if (Args.hasArg(options::OPT_fsyntax_only)) {
    Emit = EmitKind::SyntaxOnly;
  } else if (Args.hasArg(options::OPT_S)) {
    Emit = Args.hasArg(options::OPT_emit_llvm) ? EmitKind::IR
                                               : EmitKind::Assembly;
  } else if (Args.hasArg(options::OPT_c)) {
    Emit = Args.hasArg(options::OPT_emit_llvm) ? EmitKind::Bitcode
                                               : EmitKind::Object;
  } else {
    Emit = EmitKind::Program;
  }

  // 4. --environment= の決定と --emit= との整合検査。
  Environment DefaultEnv = Environment::User;
  if (Emit == EmitKind::Driver || Emit == EmitKind::Kernel)
    DefaultEnv = Environment::Kernel;
  else if (Emit == EmitKind::UEFI)
    DefaultEnv = Environment::UEFI;
  Env = DefaultEnv;

  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_environment_EQ)) {
    StringRef V = A->getValue();
    std::optional<Environment> Parsed =
        llvm::StringSwitch<std::optional<Environment>>(V)
            .Case("user", Environment::User)
            .Case("freestanding", Environment::Freestanding)
            .Case("kernel", Environment::Kernel)
            .Case("uefi", Environment::UEFI)
            .Default(std::nullopt);
    if (!Parsed) {
      D.Diag(diag::err_drv_invalid_value) << A->getSpelling() << V;
    } else {
      Env = *Parsed;
      if ((Emit == EmitKind::Driver || Emit == EmitKind::Kernel) &&
          Env != Environment::Kernel) {
        D.Diag(diag::err_drv_argument_not_allowed_with)
            << A->getAsString(Args) << (Twine("--emit=") + emitName(Emit)).str();
      } else if (Emit == EmitKind::UEFI && Env != Environment::UEFI) {
        D.Diag(diag::err_drv_argument_not_allowed_with)
            << A->getAsString(Args) << "--emit=uefi";
      } else if ((Emit == EmitKind::Program || Emit == EmitKind::Library) &&
                 (Env == Environment::Kernel || Env == Environment::UEFI)) {
        D.Diag(diag::err_drv_argument_not_allowed_with)
            << A->getAsString(Args) << (Twine("--emit=") + emitName(Emit)).str();
      }
    }
  }

  // 5. イメージの名前と、リンク専用オプション（--entry= / --attach=）の検査。
  // --name= はコンパイルでも受け、その名前のライブラリーへのインポートの印を
  // コンパイラーが出す呼び出しに付けない（docs/nocturne-clang-cli.md の 2.1）。
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_name_EQ)) {
    if (Emit == EmitKind::MergedObject)
      D.Diag(diag::err_drv_argument_not_allowed_with)
          << A->getAsString(Args) << (Twine("--emit=") + emitName(Emit)).str();
  }

  // 機能の名前は cc1 が確かめる。uefi は機能を足さない（2.4）。
  if (Env == Environment::UEFI)
    for (const Arg *A : Args.filtered(options::OPT_nocturne_feature_EQ))
      if (StringRef(A->getValue()).starts_with("+"))
        D.Diag(diag::err_drv_argument_not_allowed_with)
            << A->getAsString(Args) << "--environment=uefi";

  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_entry_EQ)) {
    if (!isLinkEmit() || Emit == EmitKind::Library ||
        Emit == EmitKind::MergedObject) {
      D.Diag(diag::err_drv_argument_not_allowed_with)
          << A->getAsString(Args) << (Twine("--emit=") + emitName(Emit)).str();
    }
  } else if (Emit == EmitKind::Driver || Emit == EmitKind::Kernel ||
             Emit == EmitKind::UEFI) {
    D.Diag(diag::err_drv_nocturne_missing_entry) << emitName(Emit);
  }

  for (const Arg *A : Args.filtered(options::OPT_nocturne_attach_EQ)) {
    if (!isLinkEmit() || Emit == EmitKind::MergedObject) {
      D.Diag(diag::err_drv_argument_not_allowed_with)
          << A->getAsString(Args) << (Twine("--emit=") + emitName(Emit)).str();
      continue;
    }
    StringRef V = A->getValue();
    auto [Name, Path] = V.split('=');
    if (Name.empty() || Path.empty())
      D.Diag(diag::err_drv_invalid_value) << A->getSpelling() << V;
  }

  // 6. --sdk= の解析（OS ビルドとプログラムビルドの完全分離）。
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_sdk_EQ)) {
    StringRef V = A->getValue();
    if (V.empty()) {
      D.Diag(diag::err_drv_invalid_value) << A->getSpelling() << V;
    } else if (V == "none") {
      SDKPath.clear();
    } else if (Env != Environment::User) {
      D.Diag(diag::err_drv_argument_not_allowed_with)
          << A->getAsString(Args)
          << (Twine("--environment=") + envName(Env)).str();
    } else {
      SDKPath = V.str();
    }
  } else if (Env == Environment::User) {
    SDKPath = "C:\\Nocturne\\SDK";
  } else {
    SDKPath.clear();
  }

  // SDK が有効な user 環境のみ OS ライブラリーフォルダーを探索対象にする。
  // <sdk>\Lib は持たない（docs/nocturne-clang-cli.md §2.3）。
  if (Env == Environment::User && !SDKPath.empty())
    getFilePaths().push_back("C:\\Nocturne\\Libraries");

  // 7. --builtin-includes=
  BuiltinIncludesEnabled = true;
  if (const Arg *A =
          Args.getLastArg(options::OPT_nocturne_builtin_includes_EQ)) {
    if (auto V = parseYesNo(D, Args, A))
      BuiltinIncludesEnabled = *V;
  }

  // 8. --tls-model=（kernel / uefi は禁止、library の direct は禁止）。
  if (Env == Environment::Kernel || Env == Environment::UEFI) {
    TLS = TLSModel::Disabled;
    if (const Arg *A = Args.getLastArg(options::OPT_nocturne_tls_model_EQ)) {
      D.Diag(diag::err_drv_argument_not_allowed_with)
          << A->getAsString(Args)
          << (Twine("--environment=") + envName(Env)).str();
    }
  } else {
    TLS = (Emit == EmitKind::Library || Emit == EmitKind::MergedObject)
              ? TLSModel::Indexed
              : TLSModel::Direct;
    if (const Arg *A = Args.getLastArg(options::OPT_nocturne_tls_model_EQ)) {
      StringRef V = A->getValue();
      if (V == "direct") {
        if (Emit == EmitKind::Library) {
          D.Diag(diag::err_drv_argument_not_allowed_with)
              << A->getAsString(Args) << "--emit=library";
        }
        TLS = TLSModel::Direct;
      } else if (V == "indexed") {
        TLS = TLSModel::Indexed;
      } else {
        D.Diag(diag::err_drv_invalid_value) << A->getSpelling() << V;
      }
    }
  }

  // 9. --simd-instructions=（呼び出し規約は変えない。uefi で yes はエラー）。
  SIMDInstructionsEnabled =
      (Env != Environment::Kernel && Env != Environment::UEFI);
  if (const Arg *A =
          Args.getLastArg(options::OPT_nocturne_simd_instructions_EQ)) {
    if (auto V = parseYesNo(D, Args, A)) {
      if (*V && Env == Environment::UEFI) {
        D.Diag(diag::err_drv_argument_not_allowed_with)
            << A->getAsString(Args) << "--environment=uefi";
      } else {
        SIMDInstructionsEnabled = *V;
      }
    }
  }

  // 10. --stack-protector=
  StackProtector = StackProtectorMode::None;
  if (const Arg *A =
          Args.getLastArg(options::OPT_nocturne_stack_protector_EQ)) {
    StringRef V = A->getValue();
    if (V == "none")
      StackProtector = StackProtectorMode::None;
    else if (V == "basic")
      StackProtector = StackProtectorMode::Basic;
    else if (V == "strong")
      StackProtector = StackProtectorMode::Strong;
    else if (V == "all")
      StackProtector = StackProtectorMode::All;
    else
      D.Diag(diag::err_drv_invalid_value) << A->getSpelling() << V;
    if (StackProtector != StackProtectorMode::None && !canaryOffset(Env))
      D.Diag(diag::err_drv_argument_not_allowed_with)
          << A->getAsString(Args)
          << (Twine("--environment=") + envName(Env)).str();
  }

  // 11. --exceptions= / --rtti= / --unwind=（kernel / uefi はすべて禁止）。
  ExceptionsEnabled = (Env == Environment::User);
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_exceptions_EQ)) {
    if (auto V = parseYesNo(D, Args, A)) {
      if (*V && (Env == Environment::Kernel || Env == Environment::UEFI)) {
        D.Diag(diag::err_drv_argument_not_allowed_with)
            << A->getAsString(Args)
            << (Twine("--environment=") + envName(Env)).str();
      } else {
        ExceptionsEnabled = *V;
      }
    }
  }

  RTTIEnabled = (Env == Environment::User);
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_rtti_EQ)) {
    if (auto V = parseYesNo(D, Args, A)) {
      if (*V && (Env == Environment::Kernel || Env == Environment::UEFI)) {
        D.Diag(diag::err_drv_argument_not_allowed_with)
            << A->getAsString(Args)
            << (Twine("--environment=") + envName(Env)).str();
      } else {
        RTTIEnabled = *V;
      }
    }
  }

  UnwindEnabled = ExceptionsEnabled;
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_unwind_EQ)) {
    if (auto V = parseYesNo(D, Args, A)) {
      if (*V && (Env == Environment::Kernel || Env == Environment::UEFI)) {
        D.Diag(diag::err_drv_argument_not_allowed_with)
            << A->getAsString(Args)
            << (Twine("--environment=") + envName(Env)).str();
      } else if (!*V && ExceptionsEnabled) {
        D.Diag(diag::err_drv_argument_not_allowed_with)
            << A->getAsString(Args) << "--exceptions=yes";
      } else {
        UnwindEnabled = *V;
      }
    }
  }

  // 12. --lto=（nos-link の LTO 実装前は none 以外エラー）。
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_lto_EQ)) {
    StringRef V = A->getValue();
    if (V == "thin" || V == "full") {
      D.Diag(diag::err_drv_unsupported_opt_for_target)
          << A->getAsString(Args) << getTripleString();
    } else if (V != "none") {
      D.Diag(diag::err_drv_invalid_value) << A->getSpelling() << V;
    }
  }

  // 13. --frame-pointer=（既定は、最適化なしとデバッグ向けで non-leaf、ほかは none）。
  FramePointer = optimizesForDebugging(Args) ? FramePointerMode::NonLeaf
                                             : FramePointerMode::None;
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_frame_pointer_EQ)) {
    StringRef V = A->getValue();
    std::optional<FramePointerMode> Parsed =
        llvm::StringSwitch<std::optional<FramePointerMode>>(V)
            .Case("none", FramePointerMode::None)
            .Case("non-leaf", FramePointerMode::NonLeaf)
            .Case("all", FramePointerMode::All)
            .Default(std::nullopt);
    if (Parsed)
      FramePointer = *Parsed;
    else
      D.Diag(diag::err_drv_invalid_value) << A->getSpelling() << V;
  }

  // 14. --debug=（外の .NDBG の粒度。full の局所の変数の表は、表を決めるまで誤り）。
  Debug = DebugTables::None;
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_debug_EQ)) {
    StringRef V = A->getValue();
    if (V == "none")
      Debug = DebugTables::None;
    else if (V == "lines")
      Debug = DebugTables::Lines;
    else if (V == "full")
      D.Diag(diag::err_drv_unsupported_opt_for_target)
          << A->getAsString(Args) << getTripleString();
    else
      D.Diag(diag::err_drv_invalid_value) << A->getSpelling() << V;
  }
}

bool Nocturne::isLinkEmit() const {
  switch (Emit) {
  case EmitKind::MergedObject:
  case EmitKind::Program:
  case EmitKind::Library:
  case EmitKind::Driver:
  case EmitKind::Kernel:
  case EmitKind::UEFI:
    return true;
  default:
    return false;
  }
}

StringRef Nocturne::getLinkKindName() const {
  switch (Emit) {
  case EmitKind::MergedObject:
    return "object";
  case EmitKind::Program:
    return "program";
  case EmitKind::Library:
    return "library";
  case EmitKind::Driver:
    return "driver";
  case EmitKind::Kernel:
    return "kernel";
  case EmitKind::UEFI:
    return "uefi";
  default:
    return "program";
  }
}

std::optional<std::string> Nocturne::getImageName(const ArgList &Args) const {
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_name_EQ))
    return std::string(A->getValue());
  // リンク出力の既定は --out= のファイル名幹（docs/nocturne-clang-cli.md の
  // 2.1）。
  if (!isLinkEmit() || Emit == EmitKind::MergedObject)
    return std::nullopt;
  const Arg *Out = Args.getLastArg(options::OPT_nocturne_out_EQ);
  StringRef Stem = Out ? llvm::sys::path::stem(Out->getValue(),
                                               llvm::sys::path::Style::windows)
                       : StringRef();
  if (Stem.empty())
    return std::nullopt;
  return Stem.str();
}

bool Nocturne::shouldAutoLinkSDK() const {
  return Env == Environment::User && !SDKPath.empty() &&
         (Emit == EmitKind::Program || Emit == EmitKind::Library);
}

std::string Nocturne::getSystemLibraryPath(StringRef FileName) const {
  SmallString<128> P("C:\\Nocturne\\Libraries");
  llvm::sys::path::append(P, llvm::sys::path::Style::windows, FileName);
  return std::string(P);
}

Tool *Nocturne::buildLinker() const { return new tools::nocturne::Linker(*this); }

void Nocturne::AddCXXStdlibLibArgs(const ArgList &Args,
                                   ArgStringList &CmdArgs) const {
  if (shouldAutoLinkSDK())
    CmdArgs.push_back(Args.MakeArgString(getSystemLibraryPath("cxx.NLIB")));
}

DerivedArgList *
Nocturne::TranslateArgs(const DerivedArgList &Args, BoundArch,
                        Action::OffloadKind) const {
  auto *DAL = new DerivedArgList(Args.getBaseArgs());
  const OptTable &Opts = getDriver().getOpts();

  for (Arg *A : Args) {
    // すでに Nocturne ツールチェーン側で消費・配線する引数は claim しておく。
    if (A->getOption().matches(options::OPT_nocturne_define_EQ)) {
      DAL->AddJoinedArg(A, Opts.getOption(options::OPT_D), A->getValue());
      A->claim();
      continue;
    }
    if (A->getOption().matches(options::OPT_nocturne_undefine_EQ)) {
      DAL->AddJoinedArg(A, Opts.getOption(options::OPT_U), A->getValue());
      A->claim();
      continue;
    }
    if (A->getOption().matches(options::OPT_nocturne_emit_EQ) ||
        A->getOption().matches(options::OPT_nocturne_out_EQ) ||
        A->getOption().matches(options::OPT_nocturne_name_EQ) ||
        A->getOption().matches(options::OPT_nocturne_entry_EQ) ||
        A->getOption().matches(options::OPT_nocturne_attach_EQ) ||
        A->getOption().matches(options::OPT_nocturne_environment_EQ) ||
        A->getOption().matches(options::OPT_nocturne_sdk_EQ) ||
        A->getOption().matches(options::OPT_nocturne_builtin_includes_EQ) ||
        A->getOption().matches(options::OPT_nocturne_tls_model_EQ) ||
        A->getOption().matches(options::OPT_nocturne_simd_instructions_EQ) ||
        A->getOption().matches(options::OPT_nocturne_stack_protector_EQ) ||
        A->getOption().matches(options::OPT_nocturne_exceptions_EQ) ||
        A->getOption().matches(options::OPT_nocturne_rtti_EQ) ||
        A->getOption().matches(options::OPT_nocturne_unwind_EQ) ||
        A->getOption().matches(options::OPT_nocturne_lto_EQ) ||
        A->getOption().matches(options::OPT_nocturne_frame_pointer_EQ) ||
        A->getOption().matches(options::OPT_nocturne_debug_EQ) ||
        A->getOption().matches(options::OPT_nocturne_feature_EQ) ||
        A->getOption().matches(options::OPT_nocturne_path_EQ)) {
      A->claim();
    }
    DAL->append(A);
  }

  if (Env != Environment::User)
    DAL->AddFlagArg(nullptr, Opts.getOption(options::OPT_ffreestanding));

  if (TLS == TLSModel::Direct)
    DAL->AddJoinedArg(nullptr, Opts.getOption(options::OPT_ftlsmodel_EQ),
                      "local-exec");
  else if (TLS == TLSModel::Indexed)
    DAL->AddJoinedArg(nullptr, Opts.getOption(options::OPT_ftlsmodel_EQ),
                      "global-dynamic");

  if (ExceptionsEnabled) {
    DAL->AddFlagArg(nullptr, Opts.getOption(options::OPT_fexceptions));
    DAL->AddFlagArg(nullptr, Opts.getOption(options::OPT_fcxx_exceptions));
  } else {
    DAL->AddFlagArg(nullptr, Opts.getOption(options::OPT_fno_exceptions));
    DAL->AddFlagArg(nullptr, Opts.getOption(options::OPT_fno_cxx_exceptions));
  }

  if (UnwindEnabled) {
    DAL->AddFlagArg(nullptr, Opts.getOption(options::OPT_funwind_tables));
  } else {
    DAL->AddFlagArg(nullptr, Opts.getOption(options::OPT_fno_unwind_tables));
    DAL->AddFlagArg(
        nullptr, Opts.getOption(options::OPT_fno_asynchronous_unwind_tables));
  }

  // カナリアは、環境が決める GSBASE の欄にある。コンパイラーは欄の位置だけを
  // モジュールに書き、GSBASE から読む。--stack-protector=none でも、関数ごとの
  // 属性（stack_protect）が保護を求めるので、欄の位置はいつも書く。
  if (std::optional<StringRef> CanaryOffset = canaryOffset(Env))
    DAL->AddJoinedArg(
        nullptr, Opts.getOption(options::OPT_mstack_protector_guard_offset_EQ),
        *CanaryOffset);
  switch (StackProtector) {
  case StackProtectorMode::None:
    break;
  case StackProtectorMode::Basic:
    DAL->AddFlagArg(nullptr, Opts.getOption(options::OPT_fstack_protector));
    break;
  case StackProtectorMode::Strong:
    DAL->AddFlagArg(nullptr,
                    Opts.getOption(options::OPT_fstack_protector_strong));
    break;
  case StackProtectorMode::All:
    DAL->AddFlagArg(nullptr, Opts.getOption(options::OPT_fstack_protector_all));
    break;
  }

  switch (FramePointer) {
  case FramePointerMode::None:
    DAL->AddFlagArg(nullptr, Opts.getOption(options::OPT_fomit_frame_pointer));
    break;
  case FramePointerMode::NonLeaf:
    // 葉の関数も rbp を一般のレジスターに使わず、フレームの連なりを保つ。
    DAL->AddFlagArg(nullptr,
                    Opts.getOption(options::OPT_fno_omit_frame_pointer));
    DAL->AddFlagArg(nullptr,
                    Opts.getOption(options::OPT_momit_leaf_frame_pointer));
    DAL->AddFlagArg(nullptr,
                    Opts.getOption(options::OPT_mreserve_frame_pointer_reg));
    break;
  case FramePointerMode::All:
    DAL->AddFlagArg(nullptr,
                    Opts.getOption(options::OPT_fno_omit_frame_pointer));
    DAL->AddFlagArg(nullptr,
                    Opts.getOption(options::OPT_mno_omit_leaf_frame_pointer));
    break;
  }

  if (Debug == DebugTables::Lines)
    DAL->AddFlagArg(nullptr, Opts.getOption(options::OPT_gline_tables_only));

  if (Env == Environment::Kernel)
    DAL->AddJoinedArg(nullptr, Opts.getOption(options::OPT_mharden_sls_EQ),
                      "return");

  if (!SIMDInstructionsEnabled)
    DAL->AddFlagArg(nullptr, Opts.getOption(options::OPT_mno_implicit_float));

  return DAL;
}

void Nocturne::AddClangSystemIncludeArgs(const ArgList &DriverArgs,
                                         ArgStringList &CC1Args) const {
  if (BuiltinIncludesEnabled) {
    SmallString<128> P(getDriver().ResourceDir);
    llvm::sys::path::append(P, "include");
    addSystemInclude(DriverArgs, CC1Args, P);
  }

  // --sdk=none（および user 以外の環境）では SDK ヘッダーを一切探索しない。
  if (Env == Environment::User && !SDKPath.empty()) {
    SmallString<128> P(SDKPath);
    appendSDKSubpath(P, "Include");
    addSystemInclude(DriverArgs, CC1Args, P);
  }
}

void Nocturne::AddClangCXXStdlibIncludeArgs(const ArgList &DriverArgs,
                                            ArgStringList &CC1Args) const {
  // --sdk=none（および user 以外の環境）では SDK C++ ヘッダーを一切探索しない。
  // 配置は <sdk>\Include\C++（Include/c++/v1 は持たない）。
  if (Env == Environment::User && !SDKPath.empty()) {
    SmallString<128> P(SDKPath);
    appendSDKSubpath(P, "Include");
    appendSDKSubpath(P, "C++");
    addSystemInclude(DriverArgs, CC1Args, P);
  }
}

SanitizerMask
Nocturne::getSupportedSanitizers(BoundArch BA,
                                 Action::OffloadKind DeviceOffloadKind) const {
  return ToolChain::getSupportedSanitizers(BA, DeviceOffloadKind) &
         ~(SanitizerKind::KCFI | SanitizerKind::Function | SanitizerKind::CFI |
           SanitizerKind::CFICastStrict | SanitizerKind::ShadowCallStack);
}

void Nocturne::addClangTargetOptions(const ArgList &DriverArgs,
                                     ArgStringList &CC1Args, BoundArch,
                                     Action::OffloadKind) const {
  // C / C++ インラインアセンブリーは常に Intel 構文（docs/nocturne-native-abi.md §0）。
  CC1Args.push_back("-inline-asm=intel");

  // 環境が決める物（kernel と uefi の関数の境の浮動小数とベクターの誤りと、
  // TLS が無いこと、uefi だけの ms_abi）は、コンパイラーが環境から決める。
  CC1Args.push_back(
      DriverArgs.MakeArgString(Twine("-nocturne-environment=") + envName(Env)));

  // 機能の名前と道の条件（docs/nocturne-clang-cli.md の 2.4）。並べた順のまま。
  for (const Arg *A : DriverArgs.filtered(options::OPT_nocturne_feature_EQ,
                                          options::OPT_nocturne_path_EQ)) {
    CC1Args.push_back(A->getOption().matches(options::OPT_nocturne_feature_EQ)
                          ? "-nocturne-feature"
                          : "-nocturne-path");
    CC1Args.push_back(A->getValue());
  }

  // user 環境は、コンパイラーが出す呼び出しを core.NLIB からインポートする。
  // 自分のイメージの名前のライブラリーは、インポートにしない（2.1、2.2）。
  if (Env == Environment::User)
    CC1Args.push_back("-nocturne-libcall-imports");
  if (std::optional<std::string> Name = getImageName(DriverArgs)) {
    CC1Args.push_back("-nocturne-image-name");
    CC1Args.push_back(DriverArgs.MakeArgString(*Name));
  }

  // スタックの頁を、低い番地へ向かって一つずつ触る（どの環境もガードの頁を持つ）。
  CC1Args.push_back("-fstack-clash-protection");

  // CoreFoundation の定数の文字列は無い（__CONSTANT_CFSTRINGS__ を出さない）。
  CC1Args.push_back("-fno-constant-cfstrings");

  // x87 と MMX は、どの環境でも使わない（docs/nocturne-native-abi.md の §0）。
  // 浮動小数とベクターは、ベクターのレジスターで扱う。
  // --simd-instructions=no のときは sse も切る（呼び出し規約は変えない）。
  // ベクターの機能は全部 sse を前提に持つので、それも全部切れる。
  static constexpr const char *AlwaysDisabled[] = {"-x87", "-mmx"};
  static constexpr const char *SIMDDisabled[] = {"-sse"};
  auto Disable = [&](llvm::ArrayRef<const char *> Features) {
    for (const char *F : Features) {
      CC1Args.push_back("-target-feature");
      CC1Args.push_back(F);
    }
  };
  Disable(AlwaysDisabled);
  if (!SIMDInstructionsEnabled)
    Disable(SIMDDisabled);
}
