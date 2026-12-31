//===--- Nocturne.cpp - Nocturne OS ToolChain Implementation ----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Nocturne のコンパイラーの起動（docs/nocturne-tsuki-cli.md）。引数は全部
// --名前=値 の形で、ビルドの宣言の項目（docs/build.md の 4 節）と 1 対 1 に
// 対応する。ここで引数を読んで確かめ、clang のドライバーと cc1 の形に直し、
// リンクでは nos-link（docs/nos.md の 6 章）を起動する。
//
//===----------------------------------------------------------------------===//

#include "Nocturne.h"
#include "clang/Basic/DiagnosticIDs.h"
#include "clang/Basic/NocturneDependencies.h"
#include "clang/Basic/NocturneDiagnostics.h"
#include "clang/Basic/TargetInfo.h"
#include "clang/Basic/TargetOptions.h"
#include "clang/Driver/Action.h"
#include "clang/Driver/Compilation.h"
#include "clang/Driver/Driver.h"
#include "clang/Driver/InputInfo.h"
#include "clang/Driver/Job.h"
#include "clang/Driver/Types.h"
#include "clang/Options/Options.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/Twine.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Object/NOS.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"
#ifdef __nocturne__
#include "llvm/Support/Nocturne/System.h"
#endif
#include "llvm/Support/raw_ostream.h"
#include <memory>
#include <optional>

using namespace clang::driver;
using namespace clang::driver::toolchains;
using namespace clang;
using namespace llvm::opt;

namespace {

using EmitKind = Nocturne::EmitKind;
using Environment = Nocturne::Environment;
using TLSModel = Nocturne::TLSModel;
using FramePointerMode = Nocturne::FramePointerMode;

// 実行環境（2.2 の「4 つの実行環境の定義」）。
enum EnvironmentTrait : unsigned {
  /// OS の上の C と C++（SDK、C++ の例外と RTTI の既定、中核のライブラリーから
  /// インポートする libcall）を持つ。持たない環境は -ffreestanding。
  Hosted = 1 << 0,
  /// TLS、例外、RTTI、巻き戻しの記録を持たない。
  Restricted = 1 << 1,
  /// アーキテクチャーの最初の水準で動き、下限の上の機能を足せない。
  FirstLevel = 1 << 2,
  /// 関数の戻りの後の投機を止める命令（-mharden-sls=return）を出す。
  HardenSLS = 1 << 3,
};

/// --simd-instructions=（関数の本体の SIMD の命令）の既定と、yes を受けるか。
enum class SIMDRule { On, Off, Forbidden };

struct EnvironmentEntry {
  llvm::StringLiteral Name;
  Environment Kind;
  unsigned Traits;
  SIMDRule SIMD;
  /// スタックの保護のカナリアの、GSBASE からの位置（docs/nocturne-native-abi.md
  /// の §0）。UEFI のファームウェアの下の GSBASE には Nocturne の欄が無い。
  llvm::StringLiteral CanaryOffset;
  /// コンパイラーが自分で出す呼び出し（memset、memcpy など）を定義するイメージ
  /// の名前。空の環境は、それを自分のイメージに組む。
  llvm::StringLiteral LibcallLibrary;

  bool has(EnvironmentTrait T) const { return Traits & T; }
};

constexpr EnvironmentEntry Environments[] = {
    {"user", Environment::User, Hosted, SIMDRule::On, "-8", "core"},
    {"freestanding", Environment::Freestanding, 0, SIMDRule::On, "-8", ""},
    {"kernel", Environment::Kernel, Restricted | HardenSLS, SIMDRule::Off, "8",
     "kernel"},
    {"uefi", Environment::UEFI, Restricted | FirstLevel, SIMDRule::Forbidden,
     "", ""},
};

constexpr unsigned environmentBit(Environment E) {
  return 1u << static_cast<unsigned>(E);
}
constexpr unsigned AnyEnvironment = ~0u;
constexpr unsigned UserOrFreestanding =
    environmentBit(Environment::User) |
    environmentBit(Environment::Freestanding);

/// --entry= の扱い：書けない、書かなければ n_process_entry、要る。
enum class EntryRule { Forbidden, ProcessDefault, Required };

// プログラムの入口は n_process_entry で、中核のライブラリーが起動の準備の後に
// 呼ぶ（docs/nocturne-native-abi.md の §5、2.1）。
constexpr llvm::StringLiteral ProcessEntry = "n_process_entry";

/// --tls-model= の既定と、direct を受けるか。
enum class TLSRule { DirectDefault, IndexedDefault, IndexedOnly };

// 出力の種類（2.1）。
struct EmitEntry {
  llvm::StringLiteral Name;
  EmitKind Kind;
  /// nos-link の --kind=。リンクしない出力は空。
  llvm::StringLiteral LinkKind;
  /// ドライバーの段の旗（-c、-S、-E、-fsyntax-only、--precompile）。リンクの
  /// 出力は 0。
  unsigned Stage;
  /// LLVM の IR で出すか（-emit-llvm）。
  bool LLVMOutput;
  /// 受ける実行環境（environmentBit の和）。user を受ければ既定は user、
  /// ほかは受ける一つ。
  unsigned AllowedEnvironments;
  EntryRule Entry;
  TLSRule TLS;
};

constexpr EmitEntry Emits[] = {
    {"object", EmitKind::Object, "", options::OPT_c, false, AnyEnvironment,
     EntryRule::Forbidden, TLSRule::DirectDefault},
    {"merged-object", EmitKind::MergedObject, "object", 0, false,
     AnyEnvironment, EntryRule::Forbidden, TLSRule::IndexedDefault},
    {"assembly", EmitKind::Assembly, "", options::OPT_S, false, AnyEnvironment,
     EntryRule::Forbidden, TLSRule::DirectDefault},
    {"preprocess", EmitKind::Preprocess, "", options::OPT_E, false,
     AnyEnvironment, EntryRule::Forbidden, TLSRule::DirectDefault},
    {"syntax-only", EmitKind::SyntaxOnly, "", options::OPT_fsyntax_only, false,
     AnyEnvironment, EntryRule::Forbidden, TLSRule::DirectDefault},
    {"ir", EmitKind::IR, "", options::OPT_S, true, AnyEnvironment,
     EntryRule::Forbidden, TLSRule::DirectDefault},
    {"bitcode", EmitKind::Bitcode, "", options::OPT_c, true, AnyEnvironment,
     EntryRule::Forbidden, TLSRule::DirectDefault},
    {"module-interface", EmitKind::ModuleInterface, "",
     options::OPT__precompile, false, AnyEnvironment, EntryRule::Forbidden,
     TLSRule::DirectDefault},
    {"pch", EmitKind::PCH, "", options::OPT__precompile, false, AnyEnvironment,
     EntryRule::Forbidden, TLSRule::DirectDefault},
    {"program", EmitKind::Program, "program", 0, false, UserOrFreestanding,
     EntryRule::ProcessDefault, TLSRule::DirectDefault},
    {"library", EmitKind::Library, "library", 0, false, UserOrFreestanding,
     EntryRule::Forbidden, TLSRule::IndexedOnly},
    {"driver", EmitKind::Driver, "driver", 0, false,
     environmentBit(Environment::Kernel), EntryRule::Required,
     TLSRule::DirectDefault},
    {"kernel", EmitKind::Kernel, "kernel", 0, false,
     environmentBit(Environment::Kernel), EntryRule::Required,
     TLSRule::DirectDefault},
    {"uefi", EmitKind::UEFI, "uefi", 0, false,
     environmentBit(Environment::UEFI), EntryRule::Required,
     TLSRule::DirectDefault},
};

template <typename T> struct Choice {
  llvm::StringLiteral Name;
  T Value;
};

/// 値の名前だけを確かめる引数の表の項。
struct Named {
  llvm::StringLiteral Name;
};

constexpr Choice<bool> YesNo[] = {{"yes", true}, {"no", false}};

constexpr Choice<TLSModel> TLSModels[] = {{"direct", TLSModel::Direct},
                                          {"indexed", TLSModel::Indexed}};

constexpr Choice<unsigned> StackProtectors[] = {
    {"none", 0},
    {"basic", options::OPT_fstack_protector},
    {"strong", options::OPT_fstack_protector_strong},
    {"all", options::OPT_fstack_protector_all}};

constexpr Choice<FramePointerMode> FramePointers[] = {
    {"none", FramePointerMode::None},
    {"non-leaf", FramePointerMode::NonLeaf},
    {"all", FramePointerMode::All}};

// 最適化の水準と、clang の -O の値。最適化なしとデバッグ向けは、フレーム
// ポインターの既定を non-leaf にする（2.4）。
struct OptimizeEntry {
  llvm::StringLiteral Name;
  llvm::StringLiteral Level;
  bool KeepsFrames;
};
constexpr OptimizeEntry Optimizations[] = {{"none", "0", true},
                                           {"debug", "g", true},
                                           {"fast", "3", false},
                                           {"size", "s", false},
                                           {"minsize", "z", false}};

// .NDBG の表の粒度。full（局所の変数の表）は、表を決めるまで使えない（2.4）。
struct DebugEntry {
  llvm::StringLiteral Name;
  bool Tables;
  llvm::StringLiteral NotReady;
};
constexpr DebugEntry DebugLevels[] = {
    {"none", false, ""},
    {"lines", true, ""},
    {"full", true,
     "局所の変数の表は、まだ決まっていない（docs/nos.md の 10 章）"}};

// リンクの時の最適化（2.4）。thin と full は、コンパイラーが中間表現の
// オブジェクトを出し、リンカーがまとめて最適化してコードにする（docs/nos.md の
// 5.7）。
constexpr Choice<LTOKind> LTOModes[] = {
    {"none", LTOK_None}, {"thin", LTOK_Thin}, {"full", LTOK_Full}};

// 値の名前を確かめて、clang の引数へ移す引数の値。
constexpr Named FPModels[] = {{"precise"}, {"strict"}, {"fast"}};
constexpr Named FPContracts[] = {{"on"}, {"off"}, {"fast"}};
constexpr Named AutoInits[] = {{"none"}, {"zero"}, {"pattern"}};
constexpr Named SignedOverflows[] = {{"undefined"}, {"trap"}};
constexpr Named Queries[] = {{"architectures"}, {"cpus"},        {"features"},
                             {"diagnostics"},   {"resource-dir"}, {"sdk"}};
// 実行の時の検査は、止める命令で知らせる物だけ。ランタイムを要る種別は、
// ランタイムを移すまで値に無い（2.4）。
constexpr Choice<bool> Sanitizers[] = {{"none", false}, {"undefined", true}};
constexpr Choice<bool> SaveTemps[] = {{"none", false}, {"out", true}};

constexpr Choice<DiagnosticOptions::TextDiagnosticFormat> DiagnosticFormats[] =
    {{"text", DiagnosticOptions::Clang},
     {"json", DiagnosticOptions::JSON},
     {"sarif", DiagnosticOptions::SARIF}};

// 警告の基の組と、その -W の名前。none は全部の警告を消す。
struct WarningSet {
  llvm::StringLiteral Name;
  llvm::ArrayRef<llvm::StringLiteral> Groups;
  bool Silence;
};
constexpr llvm::StringLiteral AllWarnings[] = {"all"};
constexpr llvm::StringLiteral ExtraWarnings[] = {"all", "extra"};
constexpr WarningSet WarningSets[] = {{"default", {}, false},
                                      {"all", AllWarnings, false},
                                      {"extra", ExtraWarnings, false},
                                      {"none", {}, true}};

// 警告ごとの制御と、警告の名前の前に付ける -W の接頭辞。
struct WarningAction {
  llvm::StringLiteral Name;
  llvm::ArrayRef<llvm::StringLiteral> Forms;
};
constexpr llvm::StringLiteral WarningOff[] = {"no-"};
constexpr llvm::StringLiteral WarningWarn[] = {"", "no-error="};
constexpr llvm::StringLiteral WarningError[] = {"error="};
constexpr WarningAction WarningActions[] = {
    {"off", WarningOff}, {"warn", WarningWarn}, {"error", WarningError}};

// 既定で誤りにする警告。
constexpr llvm::StringLiteral DefaultErrors[] = {"lifetime-safety-permissive"};

constexpr Choice<llvm::StringLiteral> DepsModuleScopes[] = {
    {"none", "none"}, {"direct", "direct"}, {"all", "all"}};

// 入力の言語（2.2）と、言語を決める拡張子。
struct LanguageEntry {
  llvm::StringLiteral Name;
  llvm::StringLiteral Extension;
  types::ID Type;
};
constexpr LanguageEntry Languages[] = {
    {"c", "c", types::TY_C},
    {"c++", "cpp", types::TY_CXX},
    {"assembly", "s", types::TY_PP_Asm},
    {"c-header", "", types::TY_CHeader},
    {"c++-header", "", types::TY_CXXHeader},
    {"c++-module", "cppm", types::TY_CXXModule},
    {"ir", "ll", types::TY_LLVM_IR},
    {"bitcode", "bc", types::TY_LLVM_BC},
    {"pcm", "npcm", types::TY_ModuleFile},
};

// リンクの入力の拡張子（docs/nos.md の 2 章）。
constexpr llvm::StringLiteral LinkInputExtensions[] = {"NOBJ", "NLIB", "NKRN"};

// Nocturne の形式の拡張子（docs/nos.md の 2 章）。
struct SuffixEntry {
  types::ID Type;
  const char *Suffix;
};
constexpr SuffixEntry Suffixes[] = {{types::TY_Object, "NOBJ"},
                                    {types::TY_LTO_BC, "NOBJ"},
                                    {types::TY_ModuleFile, "npcm"},
                                    {types::TY_PCH, "npch"}};

// 何度も書ける引数（2 章と 3 章の「複数」が可の物）。ほかの --名前=値 の引数は
// 一度だけ書ける。
constexpr unsigned RepeatableOptions[] = {
    options::OPT_nocturne_attach_EQ,     options::OPT_nocturne_include_EQ,
    options::OPT_embed_dir_EQ,           options::OPT_nocturne_define_EQ,
    options::OPT_nocturne_undefine_EQ,   options::OPT_nocturne_module_file_EQ,
    options::OPT_nocturne_module_dir_EQ, options::OPT_nocturne_feature_EQ,
    options::OPT_nocturne_path_EQ,       options::OPT_nocturne_sanitizer_EQ,
    options::OPT_nocturne_remap_path_EQ, options::OPT_nocturne_warning_EQ,
    options::OPT_nocturne_deps_extra_EQ,
};

// 値が完全パスの引数（1 章）。--attach= と --module-file= は値の中のパス。
constexpr unsigned PathOptions[] = {
    options::OPT_nocturne_out_EQ,
    options::OPT_nocturne_module_output_EQ,
    options::OPT_nocturne_include_EQ,
    options::OPT_embed_dir_EQ,
    options::OPT_nocturne_use_pch_EQ,
    options::OPT_nocturne_module_dir_EQ,
    options::OPT_nocturne_pgo_use_EQ,
    options::OPT_nocturne_pgo_sample_EQ,
    options::OPT_nocturne_debug_out_EQ,
    options::OPT_nocturne_time_trace_EQ,
    options::OPT_nocturne_diagnostics_out_EQ,
    options::OPT_nocturne_deps_out_EQ,
    options::OPT_nocturne_deps_extra_EQ,
};

// 値をそのまま clang のドライバーの引数に移す引数と、書かない時の既定
// （空は既定を渡さない）。
struct Rename {
  unsigned From;
  unsigned To;
  llvm::StringLiteral Default;
};
constexpr Rename Renames[] = {
    {options::OPT_nocturne_include_EQ, options::OPT_I, ""},
    {options::OPT_nocturne_define_EQ, options::OPT_D, ""},
    {options::OPT_nocturne_undefine_EQ, options::OPT_U, ""},
    {options::OPT_nocturne_use_pch_EQ, options::OPT_include_pch, ""},
    {options::OPT_nocturne_module_file_EQ, options::OPT_fmodule_file, ""},
    {options::OPT_nocturne_module_dir_EQ, options::OPT_fprebuilt_module_path,
     ""},
    {options::OPT_nocturne_module_name_EQ, options::OPT_fmodule_name_EQ, ""},
    {options::OPT_nocturne_remap_path_EQ, options::OPT_ffile_prefix_map_EQ, ""},
    {options::OPT_nocturne_pgo_use_EQ, options::OPT_fprofile_use_EQ, ""},
    {options::OPT_nocturne_pgo_sample_EQ, options::OPT_fprofile_sample_use_EQ,
     ""},
    {options::OPT_nocturne_time_trace_EQ, options::OPT_ftime_trace_EQ, ""},
    {options::OPT_nocturne_fp_model_EQ, options::OPT_ffp_model_EQ, "precise"},
    {options::OPT_nocturne_fp_contract_EQ, options::OPT_ffp_contract, "on"},
    {options::OPT_nocturne_template_depth_EQ, options::OPT_ftemplate_depth_EQ,
     "1024"},
    {options::OPT_nocturne_constexpr_depth_EQ, options::OPT_fconstexpr_depth_EQ,
     "512"},
    {options::OPT_nocturne_constexpr_steps_EQ, options::OPT_fconstexpr_steps_EQ,
     "1048576"},
    {options::OPT_nocturne_bracket_depth_EQ, options::OPT_fbracket_depth_EQ,
     "2048"},
    {options::OPT_nocturne_error_limit_EQ, options::OPT_ferror_limit_EQ, "20"},
};

// 値が非負の整数の引数（2.5）。
constexpr unsigned CountOptions[] = {
    options::OPT_nocturne_template_depth_EQ,
    options::OPT_nocturne_constexpr_depth_EQ,
    options::OPT_nocturne_constexpr_steps_EQ,
    options::OPT_nocturne_bracket_depth_EQ,
    options::OPT_nocturne_error_limit_EQ,
};

/// 表 Table の項から、引数 A の値の名前の物を引く。無ければ使える値を挙げて
/// 誤りにする。
template <typename Entry>
const Entry *choose(const Driver &D, const Arg *A,
                    llvm::ArrayRef<Entry> Table) {
  StringRef Value = A->getValue();
  for (const Entry &E : Table)
    if (E.Name == Value)
      return &E;
  SmallVector<StringRef, 16> Names;
  for (const Entry &E : Table)
    Names.push_back(E.Name);
  D.Diag(diag::err_drv_nocturne_invalid_value)
      << A->getSpelling() << Value << llvm::join(Names, "、");
  return nullptr;
}

/// 一度だけ書ける引数 Id の値を、表 Table から引く。書かなければ Default。
template <typename Entry>
const Entry *chooseLast(const Driver &D, const ArgList &Args, unsigned Id,
                        llvm::ArrayRef<Entry> Table, const Entry *Default) {
  const Arg *A = Args.getLastArg(Id);
  if (!A)
    return Default;
  const Entry *E = choose(D, A, Table);
  return E ? E : Default;
}

template <typename T>
T chooseValue(const Driver &D, const ArgList &Args, unsigned Id,
              llvm::ArrayRef<Choice<T>> Table, T Default) {
  const Arg *A = Args.getLastArg(Id);
  if (!A)
    return Default;
  const Choice<T> *C = choose(D, A, Table);
  return C ? C->Value : Default;
}

bool yes(const Driver &D, const ArgList &Args, unsigned Id, bool Default) {
  return chooseValue(D, Args, Id, llvm::ArrayRef(YesNo), Default);
}

/// 引数 A を、Context（たとえば --emit=kernel）と共に使えないとする。
void notAllowed(const Driver &D, const ArgList &Args, const Arg *A,
                const Twine &Context) {
  D.Diag(diag::err_drv_nocturne_not_allowed_with)
      << A->getAsString(Args) << Context.str();
}

const EmitEntry &emitEntry(EmitKind Kind) {
  return *llvm::find_if(Emits,
                        [&](const EmitEntry &E) { return E.Kind == Kind; });
}

/// 出力がリンクする物（オブジェクトかリンクの出力）か。リンクの時の最適化は、
/// この出力の翻訳単位を中間表現にする。
bool isLinkedOutput(const EmitEntry &E) {
  return !E.LinkKind.empty() || (E.Stage == options::OPT_c && !E.LLVMOutput);
}

const EnvironmentEntry &environmentEntry(Environment Kind) {
  return *llvm::find_if(
      Environments, [&](const EnvironmentEntry &E) { return E.Kind == Kind; });
}

bool isFullPath(StringRef P) {
  return llvm::sys::path::is_absolute(P, Nocturne::getPathStyle(P));
}

/// 「<名>=<パス>」と「[<名>=]<パス>」の値のパスの所。
StringRef pathOfNamedValue(StringRef Value, bool NameRequired) {
  auto [Name, Path] = Value.split('=');
  if (Path.empty() && !NameRequired)
    return Name;
  return Path;
}

bool actionHasCXXInput(const Action *A) {
  if (!A)
    return false;
  if (types::isCXX(A->getType()))
    return true;
  return llvm::any_of(A->getInputs(), actionHasCXXInput);
}

void appendPath(SmallVectorImpl<char> &Path, const Twine &A,
                const Twine &B = "") {
  llvm::sys::path::Style Style =
      Nocturne::getPathStyle(StringRef(Path.data(), Path.size()));
  llvm::sys::path::append(Path, Style, A, B);
}

} // namespace

void tools::nocturne::Linker::ConstructJob(Compilation &C, const JobAction &JA,
                                           const InputInfo &Output,
                                           const InputInfoList &Inputs,
                                           const ArgList &Args,
                                           const char *LinkingOutput) const {
  const auto &TC = static_cast<const toolchains::Nocturne &>(getToolChain());
  const Driver &D = TC.getDriver();
  const EmitEntry &Emit = emitEntry(TC.getEmitKind());
  ArgStringList CmdArgs;

  // nos-link の引数は docs/nos.md の 6 章の --out=、--kind=、--name=、
  // --entry=、--attach=、--debug-out= と、.NOBJ・.NLIB・.NKRN の入力。
  assert((Output.isFilename() || Output.isNothing()) && "Invalid output.");
  if (Output.isFilename())
    CmdArgs.push_back(
        Args.MakeArgString(Twine("--out=") + Output.getFilename()));
  CmdArgs.push_back(Args.MakeArgString(Twine("--kind=") + Emit.LinkKind));
  if (std::optional<std::string> Name = TC.getImageName(Args))
    CmdArgs.push_back(Args.MakeArgString(Twine("--name=") + *Name));
  StringRef Entry = Args.getLastArgValue(options::OPT_nocturne_entry_EQ,
                                         Emit.Entry == EntryRule::ProcessDefault
                                             ? StringRef(ProcessEntry)
                                             : StringRef());
  if (!Entry.empty())
    CmdArgs.push_back(Args.MakeArgString(Twine("--entry=") + Entry));
  for (const Arg *A : Args.filtered(options::OPT_nocturne_attach_EQ))
    CmdArgs.push_back(Args.MakeArgString(Twine("--attach=") + A->getValue()));
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_debug_out_EQ))
    CmdArgs.push_back(
        Args.MakeArgString(Twine("--debug-out=") + A->getValue()));
  // リンクの時の最適化の型と水準は、コンパイルの物と同じ（docs/nos.md の 6 章）。
  if (TC.getDefaultLTOMode() != LTOK_None) {
    CmdArgs.push_back(Args.MakeArgString(
        Twine("--lto=") + Args.getLastArgValue(options::OPT_nocturne_lto_EQ)));
    CmdArgs.push_back(Args.MakeArgString(
        Twine("--optimize=") +
        Args.getLastArgValue(options::OPT_nocturne_optimize_EQ,
                             Optimizations[0].Name)));
  }

  for (const InputInfo &II : Inputs)
    if (II.isFilename())
      CmdArgs.push_back(II.getFilename());

  // プログラムのビルドは、SDK の隣の Libraries の中核のライブラリー
  // （compiler-rt の builtins もエクスポートする）と、C++ では cxx.NLIB を
  // リンクの入力に足す。静的にリンクする物は無い（2.2）。
  if (TC.shouldAutoLinkSDK()) {
    CmdArgs.push_back(Args.MakeArgString(TC.getSDKLibraryPath("core.NLIB")));
    if (D.CCCIsCXX() || actionHasCXXInput(&JA))
      TC.AddCXXStdlibLibArgs(Args, CmdArgs);
  }

  const char *Exec = Args.MakeArgString(TC.GetLinkerPath());
  C.addCommand(std::make_unique<Command>(JA, *this, ResponseFileSupport::None(),
                                         Exec, CmdArgs, Inputs, Output));
}

llvm::Triple Nocturne::computeTargetTriple(const Driver &D,
                                           StringRef DefaultTriple,
                                           const ArgList &Args) {
  // The Nocturne compiler builds for Nocturne whatever the default target of
  // the other driver modes is; the default gives only the architecture.
  llvm::Triple Target(
      llvm::Triple(llvm::Triple::normalize(DefaultTriple)).getArchName(),
      "unknown", "nocturne");
  const SmallVector<StringRef, 4> Buildable = buildableArchitectures(Target);

  // 組めるアーキテクチャーの照会は、一つを選ばない。
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_print_EQ))
    if (StringRef(A->getValue()) == "architectures" &&
        !Args.hasArg(options::OPT_nocturne_architecture_EQ))
      return Target;

  StringRef Chosen;
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_architecture_EQ)) {
    if (!llvm::is_contained(Buildable, A->getValue())) {
      D.Diag(diag::err_drv_nocturne_architecture_unknown)
          << A->getValue() << llvm::join(Buildable, "、");
      return Target;
    }
    Chosen = A->getValue();
  } else if (Buildable.size() == 1) {
    Chosen = Buildable.front();
  } else {
    D.Diag(diag::err_drv_nocturne_architecture_choice)
        << llvm::join(Buildable, "、");
    return Target;
  }
  Target.setArch(llvm::object::getNOSArchitectureType(Chosen));
  return Target;
}

SmallVector<StringRef, 4>
Nocturne::buildableArchitectures(const llvm::Triple &Target) {
  // 組めるアーキテクチャーは、NOS のアーキテクチャーのうち、このコンパイラー
  // にコードを作る所（LLVM のターゲット）がある物。コードを作る所を読み込まない
  // 道具（構文を読むだけの物）では、名前のある全部のアーキテクチャー。
  const bool HasCodeGenerators = !llvm::TargetRegistry::targets().empty();
  SmallVector<StringRef, 4> Buildable;
  for (StringRef Name : llvm::object::getNOSArchitectureNames()) {
    llvm::Triple T(Target);
    T.setArch(llvm::object::getNOSArchitectureType(Name));
    std::string Error;
    if (!HasCodeGenerators || llvm::TargetRegistry::lookupTarget(T, Error))
      Buildable.push_back(Name);
  }
  return Buildable;
}

Nocturne::Nocturne(const Driver &D, const llvm::Triple &Triple,
                   const ArgList &Args)
    : ToolChain(D, Triple, Args) {
  getProgramPaths().push_back(getDriver().Dir);

  // Nocturne の対象は Nocturne のコンパイラーでだけ使え、ほかの起動の形の誤りは
  // BuildCompilation が出す。
  if (!D.isNocturneMode())
    return;

  // 一度だけ書ける引数の重複は誤り（1 章）。
  llvm::SmallDenseMap<unsigned, const Arg *> Seen;
  for (const Arg *A : Args) {
    const Option &O = A->getOption();
    if (O.getKind() != Option::JoinedClass ||
        !O.hasVisibilityFlag(options::NocturneOption) ||
        llvm::is_contained(RepeatableOptions, O.getID()))
      continue;
    if (!Seen.try_emplace(O.getID(), A).second)
      D.Diag(diag::err_drv_nocturne_duplicate_option) << A->getSpelling();
  }

  // パスは完全パスで渡す（1 章）。値が非負の整数の引数は、その形を確かめる。
  for (const Arg *A : Args) {
    const unsigned Id = A->getOption().getID();
    if (llvm::is_contained(PathOptions, Id) && !isFullPath(A->getValue()))
      D.Diag(diag::err_drv_nocturne_not_full_path) << A->getAsString(Args);
    uint64_t Count;
    if (llvm::is_contained(CountOptions, Id) &&
        StringRef(A->getValue()).getAsInteger(10, Count))
      D.Diag(diag::err_drv_nocturne_invalid_value)
          << A->getSpelling() << A->getValue() << "非負整数";
  }
  for (const Arg *A : Args.filtered(options::OPT_nocturne_attach_EQ,
                                    options::OPT_nocturne_module_file_EQ)) {
    const bool NameRequired =
        A->getOption().matches(options::OPT_nocturne_attach_EQ);
    StringRef Path = pathOfNamedValue(A->getValue(), NameRequired);
    if (NameRequired && pathOfNamedValue(A->getValue(), true).empty())
      D.Diag(diag::err_drv_nocturne_invalid_value)
          << A->getSpelling() << A->getValue() << "<名>=<完全パス>";
    else if (!isFullPath(Path))
      D.Diag(diag::err_drv_nocturne_not_full_path) << A->getAsString(Args);
  }

  // --emit=（2.1）。
  const EmitEntry *EmitInfo =
      chooseLast(D, Args, options::OPT_nocturne_emit_EQ, llvm::ArrayRef(Emits),
                 &emitEntry(EmitKind::Program));
  Emit = EmitInfo->Kind;
  const std::string EmitContext = (Twine("--emit=") + EmitInfo->Name).str();

  DryRun = yes(D, Args, options::OPT_nocturne_dry_run_EQ, false);
  Verbose = yes(D, Args, options::OPT_nocturne_verbose_EQ, false);
  KeepTemps = chooseValue(D, Args, options::OPT_nocturne_save_temps_EQ,
                          llvm::ArrayRef(SaveTemps), false);
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_print_EQ))
    choose(D, A, llvm::ArrayRef(Queries));

  // --environment=（2.2）。出力が受ける環境（driver と kernel は kernel、uefi
  // は uefi、program と library は user か freestanding）から選ぶ。
  const auto Allows = [&](const EnvironmentEntry &E) {
    return (EmitInfo->AllowedEnvironments & environmentBit(E.Kind)) != 0;
  };
  const EnvironmentEntry *EnvInfo = llvm::find_if(Environments, Allows);
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_environment_EQ)) {
    if (const EnvironmentEntry *Chosen =
            choose(D, A, llvm::ArrayRef(Environments))) {
      if (Allows(*Chosen))
        EnvInfo = Chosen;
      else
        notAllowed(D, Args, A, EmitContext);
    }
  }
  Env = EnvInfo->Kind;
  const std::string EnvContext =
      (Twine("--environment=") + EnvInfo->Name).str();

  // イメージの名前、入口、添付（2.1）。--name= はコンパイルでも受け、その名前の
  // ライブラリーへのインポートの印を、コンパイラーが出す呼び出しに付けない。
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_name_EQ))
    if (Emit == EmitKind::MergedObject)
      notAllowed(D, Args, A, EmitContext);
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_entry_EQ)) {
    if (EmitInfo->Entry == EntryRule::Forbidden)
      notAllowed(D, Args, A, EmitContext);
  } else if (EmitInfo->Entry == EntryRule::Required) {
    D.Diag(diag::err_drv_nocturne_required) << "--entry=" << EmitContext;
  }
  const bool ImageLink = isLinkEmit() && Emit != EmitKind::MergedObject;
  for (const Arg *A : Args.filtered(options::OPT_nocturne_attach_EQ))
    if (!ImageLink)
      notAllowed(D, Args, A, EmitContext);
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_debug_out_EQ))
    if (!isLinkEmit())
      notAllowed(D, Args, A, EmitContext);
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_module_output_EQ))
    if (Emit != EmitKind::Object)
      notAllowed(D, Args, A, EmitContext);

  // --sdk=（2.3）：user 環境だけが SDK を持つ。既定は、走っている OS の SDK。
  if (EnvInfo->has(Hosted) && !Args.hasArg(options::OPT_nocturne_sdk_EQ)) {
#ifdef __nocturne__
    SmallString<128> SDK(llvm::sys::nocturne::getSystemPath());
    llvm::sys::path::append(SDK, "SDK");
    SDKPath = std::string(SDK);
#else
    if (!Args.hasArg(options::OPT_nocturne_print_EQ))
      D.Diag(diag::err_drv_nocturne_required) << "--sdk=" << EnvContext;
#endif
  }
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_sdk_EQ)) {
    StringRef V = A->getValue();
    if (V == "none")
      SDKPath.clear();
    else if (!EnvInfo->has(Hosted))
      notAllowed(D, Args, A, EnvContext);
    else if (!isFullPath(V))
      D.Diag(diag::err_drv_nocturne_not_full_path) << A->getAsString(Args);
    else
      SDKPath = V.str();
  }
  BuiltinIncludesEnabled =
      yes(D, Args, options::OPT_nocturne_builtin_includes_EQ, true);

  // --implementation=（2.2）。
  Implementation = yes(D, Args, options::OPT_nocturne_implementation_EQ, false);

  // --tls-model=（2.1）。
  TLS = EnvInfo->has(Restricted)                  ? TLSModel::Disabled
        : EmitInfo->TLS == TLSRule::DirectDefault ? TLSModel::Direct
                                                  : TLSModel::Indexed;
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_tls_model_EQ)) {
    if (EnvInfo->has(Restricted)) {
      notAllowed(D, Args, A, EnvContext);
    } else if (const Choice<TLSModel> *C =
                   choose(D, A, llvm::ArrayRef(TLSModels))) {
      if (C->Value == TLSModel::Direct && EmitInfo->TLS == TLSRule::IndexedOnly)
        notAllowed(D, Args, A, EmitContext);
      else
        TLS = C->Value;
    }
  }

  // --simd-instructions=（2.4）。呼び出しの形は変えない。
  SIMDInstructionsEnabled = EnvInfo->SIMD == SIMDRule::On;
  if (const Arg *A =
          Args.getLastArg(options::OPT_nocturne_simd_instructions_EQ)) {
    if (const Choice<bool> *C = choose(D, A, llvm::ArrayRef(YesNo))) {
      if (C->Value && EnvInfo->SIMD == SIMDRule::Forbidden)
        notAllowed(D, Args, A, EnvContext);
      else
        SIMDInstructionsEnabled = C->Value;
    }
  }

  // --feature=（2.4）。名前は cc1 が確かめる。
  if (EnvInfo->has(FirstLevel))
    for (const Arg *A : Args.filtered(options::OPT_nocturne_feature_EQ))
      if (StringRef(A->getValue()).starts_with("+"))
        notAllowed(D, Args, A, EnvContext);

  // --stack-protector=（2.4）。
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_stack_protector_EQ))
    if (const Choice<unsigned> *C =
            choose(D, A, llvm::ArrayRef(StackProtectors))) {
      if (C->Value && EnvInfo->CanaryOffset.empty())
        notAllowed(D, Args, A, EnvContext);
      else
        StackProtectorOption = C->Value;
    }

  // --exceptions=、--rtti=、--unwind=（2.4）。kernel と uefi は持たない。
  auto restrictedYesNo = [&](unsigned Id, bool Default) {
    const Arg *A = Args.getLastArg(Id);
    if (!A)
      return Default;
    const Choice<bool> *C = choose(D, A, llvm::ArrayRef(YesNo));
    if (!C)
      return Default;
    if (C->Value && EnvInfo->has(Restricted)) {
      notAllowed(D, Args, A, EnvContext);
      return false;
    }
    return C->Value;
  };
  ExceptionsEnabled = restrictedYesNo(options::OPT_nocturne_exceptions_EQ,
                                      EnvInfo->has(Hosted));
  RTTIEnabled =
      restrictedYesNo(options::OPT_nocturne_rtti_EQ, EnvInfo->has(Hosted));
  UnwindEnabled =
      restrictedYesNo(options::OPT_nocturne_unwind_EQ, ExceptionsEnabled);
  BuiltinFunctions =
      yes(D, Args, options::OPT_nocturne_builtin_functions_EQ, true);

  // --optimize= と --frame-pointer=（2.4）。
  const OptimizeEntry *Opt =
      chooseLast(D, Args, options::OPT_nocturne_optimize_EQ,
                 llvm::ArrayRef(Optimizations), &Optimizations[0]);
  OptimizeLevel = Opt->Level;
  FramePointer = chooseValue(D, Args, options::OPT_nocturne_frame_pointer_EQ,
                             llvm::ArrayRef(FramePointers),
                             Opt->KeepsFrames ? FramePointerMode::NonLeaf
                                              : FramePointerMode::None);

  // 値の名前を確かめるだけの引数（値は clang の引数へそのまま移す）。
  for (auto [Id, Table] :
       {std::pair{options::OPT_nocturne_fp_model_EQ, llvm::ArrayRef(FPModels)},
        std::pair{options::OPT_nocturne_fp_contract_EQ,
                  llvm::ArrayRef(FPContracts)},
        std::pair{options::OPT_nocturne_auto_init_EQ,
                  llvm::ArrayRef(AutoInits)},
        std::pair{options::OPT_nocturne_signed_overflow_EQ,
                  llvm::ArrayRef(SignedOverflows)}})
    if (const Arg *A = Args.getLastArg(Id))
      choose(D, A, Table);

  // --debug=（2.4）。
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_debug_EQ))
    if (const DebugEntry *E = choose(D, A, llvm::ArrayRef(DebugLevels))) {
      if (!E->NotReady.empty())
        D.Diag(diag::err_drv_nocturne_not_ready)
            << A->getAsString(Args) << E->NotReady;
      DebugTables = E->Tables;
    }

  // --lto=（2.4）。リンクしない出力（アセンブリー、IR など）には効かない。
  if (isLinkedOutput(*EmitInfo))
    LTOMode = chooseValue(D, Args, options::OPT_nocturne_lto_EQ,
                          llvm::ArrayRef(LTOModes), LTOK_None);
  else if (const Arg *A = Args.getLastArg(options::OPT_nocturne_lto_EQ))
    choose(D, A, llvm::ArrayRef(LTOModes));

  // --pgo-use= と --pgo-sample= は一つのプロファイルの二つの形（ビルドの宣言の
  // pgo の mode）。
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_pgo_sample_EQ))
    if (Args.hasArg(options::OPT_nocturne_pgo_use_EQ))
      notAllowed(D, Args, A, "--pgo-use=");

  // --sanitizer=（2.4）。none は、それより前の物を消す。
  for (const Arg *A : Args.filtered(options::OPT_nocturne_sanitizer_EQ))
    if (const Choice<bool> *C = choose(D, A, llvm::ArrayRef(Sanitizers)))
      UndefinedSanitizer = C->Value;

  // --warnings=、--warning=（2.5）。GNU の方言の群（gnu）は、コンパイラー自身の
  // 見出しの外では誤りで、警告の制御で変えられない。
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_warnings_EQ))
    choose(D, A, llvm::ArrayRef(WarningSets));
  llvm::SmallVector<diag::kind, 64> GNUDialect;
  D.getDiags().getDiagnosticIDs()->getDiagnosticsInGroup(
      diag::Flavor::WarningOrError, "gnu", GNUDialect);
  for (const Arg *A : Args.filtered(options::OPT_nocturne_warning_EQ)) {
    auto [Name, Action] = StringRef(A->getValue()).rsplit('=');
    auto Known = [Wanted = Action](const WarningAction &W) {
      return W.Name == Wanted;
    };
    llvm::SmallVector<diag::kind, 16> Named;
    if (Action.empty() || llvm::none_of(WarningActions, Known))
      D.Diag(diag::err_drv_nocturne_invalid_value)
          << A->getSpelling() << A->getValue()
          << "<警告の名前>=off、<警告の名前>=warn、<警告の名前>=error";
    else if (!DiagnosticIDs::getGroupForWarningOption(Name))
      D.Diag(diag::err_drv_nocturne_invalid_value)
          << A->getSpelling() << A->getValue() << "--print=diagnostics の名前";
    else if (!D.getDiags().getDiagnosticIDs()->getDiagnosticsInGroup(
                 diag::Flavor::WarningOrError, Name, Named) &&
             llvm::any_of(Named, [&](diag::kind K) {
               return llvm::is_contained(GNUDialect, K);
             }))
      D.Diag(diag::err_drv_nocturne_invalid_value)
          << A->getSpelling() << A->getValue()
          << "GNU の方言（gnu の群）を含まない警告の名前";
  }
  yes(D, Args, options::OPT_nocturne_warnings_as_errors_EQ, false);

  // --diagnostics=、--diagnostics-out=（2.5）。
  DiagnosticsFormat =
      chooseValue(D, Args, options::OPT_nocturne_diagnostics_EQ,
                  llvm::ArrayRef(DiagnosticFormats), DiagnosticOptions::Clang);
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_diagnostics_out_EQ))
    if (!clang::nocturne::isStructured(DiagnosticsFormat))
      notAllowed(D, Args, A, "--diagnostics=text");

  // 依存の報告（3.1）。
  DepsSystem = yes(D, Args, options::OPT_nocturne_deps_system_EQ, true);
  DepsMisses = yes(D, Args, options::OPT_nocturne_deps_misses_EQ, true);
  DepsModules = chooseValue(D, Args, options::OPT_nocturne_deps_modules_EQ,
                            llvm::ArrayRef(DepsModuleScopes),
                            llvm::StringLiteral("direct"));
}

void Nocturne::buildInputs(const DerivedArgList &Args,
                           InputList &Inputs) const {
  const Driver &D = getDriver();
  const LanguageEntry *Forced = nullptr;
  if (Arg *A = Args.getLastArg(options::OPT_nocturne_language_EQ)) {
    A->claim();
    Forced = choose(D, A, llvm::ArrayRef(Languages));
  }

  for (const Arg *A : Args) {
    if (A->getOption().getKind() != Option::InputClass)
      continue;
    StringRef Path = A->getValue();
    if (!isFullPath(Path)) {
      D.Diag(diag::err_drv_nocturne_not_full_path) << Path;
      continue;
    }
    StringRef Extension =
        llvm::sys::path::extension(Path, Nocturne::getPathStyle(Path));
    Extension.consume_front(".");

    types::ID Type = types::TY_INVALID;
    if (llvm::any_of(LinkInputExtensions, [&](StringRef E) {
          return Extension.equals_insensitive(E);
        }))
      Type = types::TY_Object;
    else if (Forced)
      Type = Forced->Type;
    else
      for (const LanguageEntry &L : Languages)
        if (!L.Extension.empty() && Extension.equals_insensitive(L.Extension))
          Type = L.Type;

    if (Type == types::TY_INVALID) {
      D.Diag(diag::err_drv_nocturne_unknown_input_kind) << Path;
      continue;
    }
    if (D.DiagnoseInputExistence(Path, Type, /*TypoCorrect=*/false))
      Inputs.push_back(std::make_pair(Type, A));
  }
}

bool Nocturne::addDriverArgs(DerivedArgList &Args) const {
  const Driver &D = getDriver();
  const OptTable &Opts = D.getOpts();
  const EmitEntry &EmitInfo = emitEntry(Emit);

  const Arg *Out = Args.getLastArg(options::OPT_nocturne_out_EQ);
  if (Out)
    Args.AddSeparateArg(Out, Opts.getOption(options::OPT_o), Out->getValue());

  const Arg *EmitArg = Args.getLastArg(options::OPT_nocturne_emit_EQ);
  if (EmitInfo.Stage)
    Args.AddFlagArg(EmitArg, Opts.getOption(EmitInfo.Stage));
  if (EmitInfo.LLVMOutput)
    Args.AddFlagArg(EmitArg, Opts.getOption(options::OPT_emit_llvm));

  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_module_output_EQ))
    Args.AddJoinedArg(A, Opts.getOption(options::OPT_fmodule_output_EQ),
                      A->getValue());

  if (DryRun)
    Args.AddFlagArg(Args.getLastArg(options::OPT_nocturne_dry_run_EQ),
                    Opts.getOption(options::OPT__HASH_HASH_HASH));
  if (Verbose)
    Args.AddFlagArg(Args.getLastArg(options::OPT_nocturne_verbose_EQ),
                    Opts.getOption(options::OPT_v));

  // --out= は、syntax-only と --dry-run=yes と、照会して終わる起動のほかで要る
  // （2.1）。
  const bool Query = Args.hasArg(options::OPT_help) ||
                     Args.hasArg(options::OPT__version) ||
                     Args.hasArg(options::OPT_nocturne_print_EQ);
  if (!Out && !Query && !DryRun && Emit != EmitKind::SyntaxOnly)
    D.Diag(diag::err_drv_nocturne_required)
        << "--out=" << (Twine("--emit=") + EmitInfo.Name).str();

  return KeepTemps;
}

void Nocturne::printQuery(StringRef Item) const {
  llvm::raw_ostream &OS = llvm::outs();
  if (Item == "resource-dir") {
    OS << getDriver().ResourceDir << '\n';
    return;
  }
  if (Item == "architectures") {
    for (StringRef Name : buildableArchitectures(getTriple()))
      OS << Name << '\n';
    return;
  }
  if (Item == "sdk") {
    OS << (SDKPath.empty() ? StringRef("none") : StringRef(SDKPath)) << '\n';
    return;
  }
  if (Item == "diagnostics") {
    // --warning= に書ける警告の名前。
    for (const std::string &Flag : DiagnosticIDs::getDiagnosticFlags()) {
      StringRef Name(Flag);
      if (Name.consume_front("-W") && !Name.starts_with("no-"))
        OS << Name << '\n';
    }
    return;
  }

  // 調律の名前（道の条件の tune:）と機能の名前は、このアーキテクチャーの
  // ターゲットが持つ（docs/nos.md の 3.11、5.3）。
  if (Item != "cpus" && Item != "features")
    return;
  TargetOptions Options;
  Options.Triple = getTriple().str();
  std::unique_ptr<TargetInfo> Target(
      TargetInfo::CreateTargetInfo(getDriver().getDiags(), Options));
  if (!Target)
    return;
  SmallVector<StringRef, 256> Names;
  if (Item == "cpus")
    Target->fillValidTuneCPUList(Names);
  else if (Item == "features")
    Target->fillNocturneFeatureNames(Names);
  for (StringRef Name : Names)
    OS << Name << '\n';
}

llvm::sys::path::Style Nocturne::getPathStyle(StringRef Path) {
  return Path.size() >= 2 && llvm::isAlpha(Path[0]) && Path[1] == ':'
             ? llvm::sys::path::Style::windows
             : llvm::sys::path::Style::native;
}

const char *Nocturne::getFileSuffix(types::ID Type) {
  for (const SuffixEntry &E : Suffixes)
    if (E.Type == Type)
      return E.Suffix;
  return nullptr;
}

bool Nocturne::isLinkEmit() const { return !emitEntry(Emit).LinkKind.empty(); }

std::optional<std::string> Nocturne::getImageName(const ArgList &Args) const {
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_name_EQ))
    return std::string(A->getValue());
  // リンクの出力の既定は --out= のファイル名の幹（2.1）。
  if (!isLinkEmit() || Emit == EmitKind::MergedObject)
    return std::nullopt;
  const Arg *Out = Args.getLastArg(options::OPT_nocturne_out_EQ);
  if (!Out)
    return std::nullopt;
  StringRef Stem = llvm::sys::path::stem(
      Out->getValue(), Nocturne::getPathStyle(Out->getValue()));
  if (Stem.empty())
    return std::nullopt;
  return Stem.str();
}

bool Nocturne::shouldAutoLinkSDK() const {
  return environmentEntry(Env).has(Hosted) && !SDKPath.empty() &&
         (Emit == EmitKind::Program || Emit == EmitKind::Library);
}

std::string Nocturne::getSDKLibraryPath(StringRef FileName) const {
  // SDK のフォルダーの隣の Libraries。
  llvm::sys::path::Style Style = Nocturne::getPathStyle(SDKPath);
  SmallString<128> P(llvm::sys::path::parent_path(SDKPath, Style));
  llvm::sys::path::append(P, Style, "Libraries", FileName);
  return std::string(P);
}

Tool *Nocturne::buildLinker() const {
  return new tools::nocturne::Linker(*this);
}

void Nocturne::AddCXXStdlibLibArgs(const ArgList &Args,
                                   ArgStringList &CmdArgs) const {
  if (shouldAutoLinkSDK())
    CmdArgs.push_back(Args.MakeArgString(getSDKLibraryPath("cxx.NLIB")));
}

DerivedArgList *Nocturne::TranslateArgs(const DerivedArgList &Args, BoundArch,
                                        Action::OffloadKind) const {
  auto *DAL = new DerivedArgList(Args.getBaseArgs());
  const OptTable &Opts = getDriver().getOpts();
  auto Flag = [&](unsigned Id) {
    DAL->AddFlagArg(nullptr, Opts.getOption(Id));
  };
  auto Joined = [&](unsigned Id, StringRef Value) {
    DAL->AddJoinedArg(nullptr, Opts.getOption(Id), Value);
  };
  auto Move = [&](const Arg *Base, unsigned Id, StringRef Value) {
    const Option O = Opts.getOption(Id);
    if (O.getKind() == Option::SeparateClass ||
        O.getKind() == Option::JoinedOrSeparateClass)
      DAL->AddSeparateArg(Base, O, Value);
    else
      DAL->AddJoinedArg(Base, O, Value);
  };

  // 引数は全部そのまま渡し（コンパイラーとリンカーのジョブが Nocturne の引数
  // も読む）、Nocturne の引数の直後に、それを直した clang の引数を置く（並びは
  // 書いた順のまま）。--environment= は、決めた環境の一つに置き換える（ジョブ
  // は、--emit= から環境を決め直さない）。
  for (Arg *A : Args) {
    const Option &O = A->getOption();
    if (O.matches(options::OPT_nocturne_environment_EQ)) {
      A->claim();
      continue;
    }
    DAL->append(A);
    if (!O.hasVisibilityFlag(options::NocturneOption) ||
        O.matches(options::OPT_embed_dir_EQ))
      continue;
    A->claim();
    for (const Rename &R : Renames)
      if (O.matches(R.From))
        Move(A, R.To, A->getValue());
  }
  Joined(options::OPT_nocturne_environment_EQ, environmentEntry(Env).Name);
  for (const Rename &R : Renames)
    if (!R.Default.empty() && !Args.hasArg(R.From))
      Move(nullptr, R.To, R.Default);

  // SDK の C++ のモジュール（<sdk>\Modules）は、--module-dir= の後に探す。
  if (environmentEntry(Env).has(Hosted) && !SDKPath.empty()) {
    SmallString<128> Modules(SDKPath);
    appendPath(Modules, "Modules");
    Joined(options::OPT_fprebuilt_module_path, Modules);
  }

  const EnvironmentEntry &EnvInfo = environmentEntry(Env);
  if (!EnvInfo.has(Hosted))
    Flag(options::OPT_ffreestanding);
  // C の標準ライブラリーの関数を実装する翻訳単位は、その関数の意味を前提に
  // しない：本体を、同じ関数の呼び出しに置き換えない。
  if (!BuiltinFunctions)
    Flag(options::OPT_fno_builtin);

  Joined(options::OPT_O, OptimizeLevel);

  // リンクの時の最適化は、thin と full のどちらでも同じ中間表現を出し、どちらで
  // まとめるかはリンカーが決める（docs/nos.md の 5.7）。
  if (LTOMode != LTOK_None)
    Flag(options::OPT_funified_lto);

  if (TLS == TLSModel::Direct)
    Joined(options::OPT_ftlsmodel_EQ, "local-exec");
  else if (TLS == TLSModel::Indexed)
    Joined(options::OPT_ftlsmodel_EQ, "global-dynamic");

  if (ExceptionsEnabled) {
    Flag(options::OPT_fexceptions);
    Flag(options::OPT_fcxx_exceptions);
  } else {
    Flag(options::OPT_fno_exceptions);
    Flag(options::OPT_fno_cxx_exceptions);
  }
  Flag(RTTIEnabled ? options::OPT_frtti : options::OPT_fno_rtti);
  if (UnwindEnabled) {
    Flag(options::OPT_funwind_tables);
  } else {
    Flag(options::OPT_fno_unwind_tables);
    Flag(options::OPT_fno_asynchronous_unwind_tables);
  }

  // カナリアは、環境が決める GSBASE の欄にある。--stack-protector=none でも、
  // 関数ごとの属性（stack_protect）が保護を求めるので、欄の位置はいつも書く。
  if (!EnvInfo.CanaryOffset.empty())
    Joined(options::OPT_mstack_protector_guard_offset_EQ, EnvInfo.CanaryOffset);
  if (StackProtectorOption)
    Flag(StackProtectorOption);

  switch (FramePointer) {
  case FramePointerMode::None:
    Flag(options::OPT_fomit_frame_pointer);
    break;
  case FramePointerMode::NonLeaf:
    // 葉の関数も rbp を一般のレジスターに使わず、フレームの連なりを保つ。
    Flag(options::OPT_fno_omit_frame_pointer);
    Flag(options::OPT_momit_leaf_frame_pointer);
    Flag(options::OPT_mreserve_frame_pointer_reg);
    break;
  case FramePointerMode::All:
    Flag(options::OPT_fno_omit_frame_pointer);
    Flag(options::OPT_mno_omit_leaf_frame_pointer);
    break;
  }

  if (DebugTables)
    Flag(options::OPT_gline_tables_only);

  if (EnvInfo.has(HardenSLS))
    Joined(options::OPT_mharden_sls_EQ, "return");

  if (!SIMDInstructionsEnabled)
    Flag(options::OPT_mno_implicit_float);

  if (Args.getLastArgValue(options::OPT_nocturne_signed_overflow_EQ) == "trap")
    Flag(options::OPT_ftrapv);
  StringRef AutoInit = Args.getLastArgValue(options::OPT_nocturne_auto_init_EQ);
  if (!AutoInit.empty() && AutoInit != "none")
    Joined(options::OPT_ftrivial_auto_var_init, AutoInit);

  if (UndefinedSanitizer) {
    Joined(options::OPT_fsanitize_EQ, "undefined");
    Joined(options::OPT_fsanitize_trap_EQ, "undefined");
  }

  // 警告：既定の誤り、基の組、誤りへの格上げ、警告ごとの制御の順（後の物が
  // 勝つ）。
  for (StringRef Name : DefaultErrors)
    Joined(options::OPT_W_Joined, DAL->MakeArgString(Twine("error=") + Name));
  if (const Arg *A = Args.getLastArg(options::OPT_nocturne_warnings_EQ)) {
    for (const WarningSet &W : WarningSets)
      if (W.Name == A->getValue()) {
        for (StringRef Group : W.Groups)
          Joined(options::OPT_W_Joined, Group);
        if (W.Silence)
          Flag(options::OPT_w);
      }
  }
  if (Args.getLastArgValue(options::OPT_nocturne_warnings_as_errors_EQ) ==
      "yes")
    Joined(options::OPT_W_Joined, "error");
  for (const Arg *A : Args.filtered(options::OPT_nocturne_warning_EQ)) {
    auto [Name, Action] = StringRef(A->getValue()).rsplit('=');
    for (const WarningAction &W : WarningActions)
      if (W.Name == Action)
        for (StringRef Form : W.Forms)
          Joined(options::OPT_W_Joined, DAL->MakeArgString(Twine(Form) + Name));
  }
  return DAL;
}

void Nocturne::AddClangSystemIncludeArgs(const ArgList &DriverArgs,
                                         ArgStringList &CC1Args) const {
  if (BuiltinIncludesEnabled) {
    // Nocturne の形の見出し（<resource>/include/nocturne：int が 64 bit の対象の
    // x86 の intrinsic）を、組み込みの見出しより先に探す。
    SmallString<128> Own(getDriver().ResourceDir);
    llvm::sys::path::append(Own, "include", "nocturne");
    addSystemInclude(DriverArgs, CC1Args, Own);
    SmallString<128> P(getDriver().ResourceDir);
    llvm::sys::path::append(P, "include");
    addSystemInclude(DriverArgs, CC1Args, P);
  }

  // SDK の見出しは、SDK を持つ user 環境だけが探す（2.2）。
  if (environmentEntry(Env).has(Hosted) && !SDKPath.empty()) {
    SmallString<128> P(SDKPath);
    appendPath(P, "Include");
    addSystemInclude(DriverArgs, CC1Args, P);
  }
}

void Nocturne::AddClangCXXStdlibIncludeArgs(const ArgList &DriverArgs,
                                            ArgStringList &CC1Args) const {
  // C++ の標準ライブラリーの見出しは、コンパイラーの組み込みの見出しの c++
  // （2.3）。C の見出しを包むので、プログラムのフォルダーより前に探す。持つ物は
  // 環境で決まる（__config_site が __STDC_HOSTED__ で選ぶ）。
  if (BuiltinIncludesEnabled) {
    SmallString<128> P(getDriver().ResourceDir);
    llvm::sys::path::append(P, "include", "c++");
    CC1Args.push_back("-nocturne-implementation-headers");
    CC1Args.push_back(DriverArgs.MakeArgString(P));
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
  // C と C++ のインラインアセンブリーは Intel 構文（docs/nocturne-native-abi.md
  // の §0）。
  CC1Args.push_back("-inline-asm=intel");

  // リンクの時の最適化の中間表現は、オブジェクト（.NOBJ）の OBJECT_IR の表に
  // 入れて出す（docs/nos.md の 5.7）。
  if (LTOMode != LTOK_None)
    CC1Args.push_back("-nocturne-ir-object");

  // 環境が決める物（kernel と uefi の関数の境の浮動小数とベクターの誤り、TLS が
  // 無いこと、uefi だけの ms_abi）は、コンパイラーが環境から決める。
  // The language of a Nocturne program is the Nocturne dialect.
  CC1Args.push_back("-nocturne-dialect");
  // 実装に属す翻訳単位（コンパイラーのランタイムと C++ の標準ライブラリーの
  // ソース）は、実装の名前を書く。
  if (Implementation)
    CC1Args.push_back("-nocturne-implementation");
  CC1Args.push_back(DriverArgs.MakeArgString(Twine("-nocturne-environment=") +
                                             environmentEntry(Env).Name));

  // 機能の名前と道の条件（2.4）。並べた順のまま。
  for (const Arg *A : DriverArgs.filtered(options::OPT_nocturne_feature_EQ,
                                          options::OPT_nocturne_path_EQ)) {
    CC1Args.push_back(A->getOption().matches(options::OPT_nocturne_feature_EQ)
                          ? "-nocturne-feature"
                          : "-nocturne-path");
    CC1Args.push_back(A->getValue());
  }

  // コンパイラーが出す呼び出しは、環境が決めるライブラリー（user は中核の
  // ライブラリー、kernel はカーネルのイメージ）からインポートする。自分の
  // イメージの名前のライブラリーは、インポートにしない（2.1、2.2）。
  if (StringRef Library = environmentEntry(Env).LibcallLibrary;
      !Library.empty())
    CC1Args.push_back(
        DriverArgs.MakeArgString("-nocturne-libcall-imports=" + Library));
  if (std::optional<std::string> Name = getImageName(DriverArgs)) {
    CC1Args.push_back("-nocturne-image-name");
    CC1Args.push_back(DriverArgs.MakeArgString(*Name));
  }

  // 診断に出すパスの置き換え（--remap-path= の「診断」）。
  for (const Arg *A :
       DriverArgs.filtered(options::OPT_nocturne_remap_path_EQ)) {
    CC1Args.push_back("-nocturne-diagnostics-path-map");
    CC1Args.push_back(A->getValue());
  }

  // スタックの頁を、低い番地へ向かって一つずつ触る（どの環境もガードの頁を
  // 持つ）。
  CC1Args.push_back("-fstack-clash-protection");

  // CoreFoundation の定数の文字列は無い（__CONSTANT_CFSTRINGS__ を出さない）。
  CC1Args.push_back("-fno-constant-cfstrings");

  // x87 と MMX は、どの環境でも使わない（docs/nocturne-native-abi.md の §0）。
  // --simd-instructions=no のときは sse も切る（呼び出しの形は変えない。
  // ベクターの機能は全部 sse を前提に持つので、それも全部切れる）。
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

void Nocturne::addClangReportArgs(Compilation &C,
                                  ArgStringList &CC1Args) const {
  const ArgList &Args = C.getArgs();
  // cc1 の各ジョブは、自分の部分を一時ファイルに書く。全部のジョブの後に
  // finishCompilation がまとめる。
  auto Fragment = [&](StringRef Suffix) {
    return C.addTempFile(
        Args.MakeArgString(getDriver().GetTemporaryPath("report", Suffix)));
  };

  if (Args.hasArg(options::OPT_nocturne_deps_out_EQ)) {
    const char *Path = Fragment("ndep");
    DepsFragments.push_back(Path);
    CC1Args.push_back("-nocturne-deps-file");
    CC1Args.push_back(Path);
    if (DepsSystem)
      CC1Args.push_back("-nocturne-deps-system");
    if (DepsMisses)
      CC1Args.push_back("-nocturne-deps-misses");
    CC1Args.push_back(
        Args.MakeArgString(Twine("-nocturne-deps-modules=") + DepsModules));
  }

  if (clang::nocturne::isStructured(DiagnosticsFormat)) {
    const char *Path = Fragment("json");
    DiagnosticsFragments.push_back(Path);
    CC1Args.push_back("-fdiagnostics-format");
    CC1Args.push_back(DiagnosticsFormat == DiagnosticOptions::SARIF ? "sarif"
                                                                    : "json");
    CC1Args.push_back("-nocturne-diagnostics-file");
    CC1Args.push_back(Path);
  }
}

bool Nocturne::finishCompilation(Compilation &C, bool Succeeded) const {
  const Driver &D = getDriver();
  const ArgList &Args = C.getArgs();
  if (!D.isNocturneMode())
    return true;
  bool Written = true;

  // 依存の報告（3 章）。失敗の時は出力しない（前の報告も残さない）。何も
  // 走らせない起動（--dry-run=yes と、照会して終わる起動）は書かない。
  const Arg *DepsOut = Args.getLastArg(options::OPT_nocturne_deps_out_EQ);
  if (DepsOut && !DryRun) {
    if (!Succeeded) {
      llvm::sys::fs::remove(DepsOut->getValue());
    } else if (!C.getJobs().empty()) {
      using Kind = clang::nocturne::DependencyKind;
      clang::nocturne::DependencyReport Report;
      // 生成した全部の成果物：主出力、.npcm、.NDBG。
      if (Emit != EmitKind::SyntaxOnly)
        if (const Arg *A = Args.getLastArg(options::OPT_nocturne_out_EQ))
          Report.add(Kind::Out, A->getValue());
      for (unsigned Id : {options::OPT_nocturne_module_output_EQ,
                          options::OPT_nocturne_debug_out_EQ})
        if (const Arg *A = Args.getLastArg(Id))
          Report.add(Kind::Out, A->getValue());
      for (const Arg *A : Args.filtered(options::OPT_INPUT))
        Report.add(Kind::In, A->getValue());
      for (const Arg *A : Args.filtered(options::OPT_nocturne_use_pch_EQ,
                                        options::OPT_nocturne_pgo_use_EQ,
                                        options::OPT_nocturne_pgo_sample_EQ,
                                        options::OPT_nocturne_deps_extra_EQ))
        Report.add(Kind::Dep, A->getValue());

      llvm::Error Error = llvm::Error::success();
      for (const std::string &Fragment : DepsFragments)
        if (!Error)
          Error = Report.addFile(Fragment);
      if (!Error)
        Error = Report.write(DepsOut->getValue());
      if (Error) {
        D.Diag(diag::err_drv_nocturne_report)
            << "依存の報告" << DepsOut->getValue()
            << llvm::toString(std::move(Error));
        llvm::sys::fs::remove(DepsOut->getValue());
        Written = false;
      }
    }
  }

  // 構造化した診断（2.5）。成功でも失敗でも書く。ドライバー自身の診断を先に
  // 置くので、ドライバーがこの後に出す診断は無い。
  if (clang::nocturne::isStructured(DiagnosticsFormat) &&
      D.NocturneDriverDiagnostics) {
    StringRef Out =
        Args.getLastArgValue(options::OPT_nocturne_diagnostics_out_EQ);
    if (llvm::Error Error = clang::nocturne::writeStructuredDiagnostics(
            DiagnosticsFormat, DiagnosticsFragments,
            *D.NocturneDriverDiagnostics, Out)) {
      // 構造化した文書を書けない時は、そのことを知らせる先は標準エラーだけ。
      llvm::errs() << D.Name << ": error: 構造化した診断 '" << Out
                   << "' を書けない：" << llvm::toString(std::move(Error))
                   << '\n';
      Written = false;
    }
  }
  return Written;
}
