//===- Nocturne/DynamicLibrary.inc - Nocturne DynamicLibrary ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Nocturne のライブラリーは .NLIB のイメージで、中核のライブラリーが読み込み、
// シンボルはイメージのハンドルとプロバイダーの名前の二段で引く
// （docs/records/nos-20261127/sekkei.md の 2.8）。読み込んだイメージは
// プロセスの終わりまで外れない。
//
// - 文書から読み込むライブラリー：契約（プロバイダー、major、要る minor）を
//   名指す形（getPermanentLibrary の Nocturne の形。n_image_load の実装の
//   読み込み）は、そのプロバイダーのエクスポートを引く。契約を名指さない形
//   （getPermanentLibrary(filename)、getLibrary、LoadLibraryPermanently）は依存
//   の読み込み（n_image_load_dependency）で、イメージの中を名前だけで引く。
// - プロセスの SINGLE の提供者（getPermanentProvider。n_image_for_provider）：
//   プログラムが名指した中核のライブラリーと C++ のランタイムの、そのプロバイダー
//   のエクスポートを引く。
// - プロセスのハンドル（filename が null）：AddSymbol の記号、名指した
//   ライブラリー（上の二つ）、このイメージに静的に結んだ compiler-rt の
//   builtins の順に引く。プロセスの全部のイメージを名前で探す口は無い。
//
//===----------------------------------------------------------------------===//

#include <cstring>
#include <memory>
#include <nocturne.h>
#include <string>

namespace {

/// 読み込んだライブラリーのハンドルが指す記録。イメージは外れないので、記録も
/// プロセスの終わりまで残り、同じイメージとプロバイダーには同じ記録を返す。
struct NocturneLibrary {
  const struct n_image *Image;
  /// 引くプロバイダー。空ならイメージの中を名前だけで引く。
  std::string Provider;
};

/// SymbolsMutex の下で使う。
std::vector<std::unique_ptr<NocturneLibrary>> &nocturneLibraries() {
  static std::vector<std::unique_ptr<NocturneLibrary>> Libraries;
  return Libraries;
}

void *nocturneLibraryHandle(const struct n_image *Image, const char *Provider) {
  auto &G = getGlobals();
  SmartScopedLock<true> Lock(G.SymbolsMutex);
  for (auto &L : nocturneLibraries())
    if (L->Image == Image && L->Provider == Provider)
      return L.get();
  nocturneLibraries().push_back(
      std::make_unique<NocturneLibrary>(NocturneLibrary{Image, Provider}));
  return nocturneLibraries().back().get();
}

/// 呼んだスレッドの最後の読み込みが失敗した理由の文。
std::string nocturneLoadFailure(const char *File, n_result R) {
  std::string Text = std::string(File) + "：";
  struct n_link_failure F;
  if (n_image_failure(&F) < 0)
    return Text + n_result_text(R);
  switch (F.reason) {
  case N_LINK_PROVIDER:
    Text += "要るプロバイダーが無い";
    break;
  case N_LINK_VERSION:
    Text += "提供者の版が要求に合わない";
    break;
  case N_LINK_SYMBOL:
    Text += "要るシンボルが無い";
    break;
  case N_LINK_CYCLE:
    Text += "プロバイダーの依存に輪がある";
    break;
  case N_LINK_SINGLE:
    Text += "プロセスに一つのプロバイダーの結び付けが合わない";
    break;
  case N_LINK_REPLACEMENT:
    Text += "置き換えの項が置き換えられるエクスポートを指さない";
    break;
  case N_LINK_ABI:
    Text += "nocturne.abi を要求できないイメージが要求した";
    break;
  case N_LINK_KIND:
    Text += "イメージの種類が読み込みに合わないか、壊れている";
    break;
  case N_LINK_CONFLICT:
    Text += "プログラムが提供するプロバイダーを、ほかのイメージも提供する";
    break;
  case N_LINK_RUNTIME:
    Text += "プロセスのランタイムを二つ目として読み込もうとした";
    break;
  default:
    Text += n_result_text(R);
    break;
  }
  Text += std::string("（") + F.image + " の要求 " + F.provider + " " +
          std::to_string(F.major) + "." + std::to_string(F.minor);
  if (F.symbol[0])
    Text += std::string(" の ") + F.symbol;
  return Text + "）";
}

/// 読むために開いた文書 File を、Provider の契約（Provider が null なら依存の
/// 読み込み）で読み込み、ハンドルを返す。読み込めなければ null。
void *nocturneLoad(const char *File, const char *Provider, unsigned Major,
                   unsigned Minor, std::string *Err) {
  n_handle Document = n_document_open(File, N_DOCUMENT_READ);
  if (Document < 0) {
    if (Err)
      *Err = std::string(File) + "：" + n_result_text(Document);
    return nullptr;
  }
  const struct n_image *Image = nullptr;
  n_result R = Provider ? n_image_load(Document, -1, Provider, Major, Minor,
                                       &Image)
                        : n_image_load_dependency(Document, -1, &Image);
  n_handle_close(Document);
  if (R < 0) {
    if (Err)
      *Err = nocturneLoadFailure(File, R);
    return nullptr;
  }
  return nocturneLibraryHandle(Image, Provider ? Provider : "");
}

// compiler-rt の builtins：どのイメージにも静的に結ぶ（sekkei.md の 2.7）ので、
// どの .NLIB のエクスポートにも無い。LLVM の x86-64 のコードが自分では作らずに
// 呼ぶもの（128 bit の整数、128 bit の整数と x87 の数の変換、半精度と bfloat16、
// powi、複素数の乗除）の、このイメージの中の実体。
#define NOCTURNE_RUNTIME_SYMBOLS(X)                                            \
  X(__divti3) X(__modti3) X(__udivti3) X(__umodti3) X(__divmodti4)             \
  X(__udivmodti4) X(__multi3) X(__muloti4) X(__mulodi4) X(__mulosi4)           \
  X(__ashlti3) X(__ashrti3) X(__lshrti3) X(__negti2) X(__popcountti2)          \
  X(__clzti2) X(__ctzti2) X(__ffsti2) X(__parityti2) X(__cmpti2) X(__ucmpti2)  \
  X(__fixsfti) X(__fixdfti) X(__fixxfti) X(__fixunssfti) X(__fixunsdfti)       \
  X(__fixunsxfti) X(__floattisf) X(__floattidf) X(__floattixf)                 \
  X(__floatuntisf) X(__floatuntidf) X(__floatuntixf) X(__fixxfdi)              \
  X(__fixunsxfdi) X(__fixunsxfsi) X(__floatdixf) X(__floatundixf)              \
  X(__extendhfsf2) X(__extendhfdf2) X(__extendhfxf2) X(__truncsfhf2)           \
  X(__truncdfhf2) X(__truncxfhf2) X(__truncsfbf2) X(__truncdfbf2)              \
  X(__extendbfsf2) X(__gnu_f2h_ieee) X(__gnu_h2f_ieee) X(__powisf2)            \
  X(__powidf2) X(__powixf2) X(__mulsc3) X(__muldc3) X(__mulxc3) X(__divsc3)    \
  X(__divdc3) X(__divxc3)

// 番地だけを取る。名前はコンパイラーの組み込みの名前とぶつからないように、
// 別の名前の宣言にアセンブラーの名前を付ける。
#define NOCTURNE_DECLARE_RUNTIME(Name)                                         \
  extern "C" void nocturne_runtime_##Name() asm(#Name);
NOCTURNE_RUNTIME_SYMBOLS(NOCTURNE_DECLARE_RUNTIME)
#undef NOCTURNE_DECLARE_RUNTIME

struct NocturneRuntimeSymbol {
  const char *Name;
  void (*Address)();
};
#define NOCTURNE_RUNTIME_ENTRY(Name) {#Name, &nocturne_runtime_##Name},
const NocturneRuntimeSymbol NocturneRuntimeSymbols[] = {
    NOCTURNE_RUNTIME_SYMBOLS(NOCTURNE_RUNTIME_ENTRY)};
#undef NOCTURNE_RUNTIME_ENTRY
#undef NOCTURNE_RUNTIME_SYMBOLS

} // namespace

DynamicLibrary::HandleSet::~HandleSet() {
  // llvm_shutdown called, Return to default
  DynamicLibrary::SearchOrder = DynamicLibrary::SO_Linker;
}

void *DynamicLibrary::HandleSet::DLOpen(const char *File, std::string *Err) {
  // プロセスのハンドルは、Windows と同じくハンドルの集まり。
  if (!File)
    return &getGlobals().OpenedHandles;
  void *Handle = nocturneLoad(File, nullptr, 0, 0, Err);
  return Handle ? Handle : &Invalid;
}

// イメージは外さない：記録は残り、同じイメージをまた開けば同じハンドルになる。
void DynamicLibrary::HandleSet::DLClose(void *Handle) {}

static void *DoSearch(const char *SymbolName) {
  for (const NocturneRuntimeSymbol &S : NocturneRuntimeSymbols)
    if (!strcmp(S.Name, SymbolName))
      return reinterpret_cast<void *>(S.Address);
  return nullptr;
}

void *DynamicLibrary::HandleSet::DLSym(void *Handle, const char *Symbol) {
  Globals &G = getGlobals();
  if (Handle == &G.OpenedHandles) {
    SmartScopedLock<true> Lock(G.SymbolsMutex);
    auto I = G.ExplicitSymbols.find(Symbol);
    if (I != G.ExplicitSymbols.end())
      return I->second;
    if (void *Ptr = G.OpenedHandles.LibLookup(Symbol, SearchOrder))
      return Ptr;
    return DoSearch(Symbol);
  }
  auto *L = static_cast<NocturneLibrary *>(Handle);
  return n_image_symbol(L->Image, L->Provider.empty() ? nullptr
                                                      : L->Provider.c_str(),
                        Symbol);
}

DynamicLibrary DynamicLibrary::getPermanentLibrary(const char *FileName,
                                                   const char *Provider,
                                                   unsigned Major,
                                                   unsigned Minor,
                                                   std::string *Err) {
  void *Handle = nocturneLoad(FileName, Provider, Major, Minor, Err);
  if (!Handle)
    return DynamicLibrary(&Invalid);
  auto &G = getGlobals();
  SmartScopedLock<true> Lock(G.SymbolsMutex);
  G.OpenedHandles.AddLibrary(Handle, /*IsProcess*/ false, /*CanClose*/ false);
  return DynamicLibrary(Handle);
}

DynamicLibrary DynamicLibrary::getPermanentProvider(const char *Provider,
                                                    unsigned Major,
                                                    std::string *Err) {
  const struct n_image *Image = n_image_for_provider(Provider, Major);
  if (!Image) {
    if (Err)
      *Err = std::string("プロセスに、プロセスに一つのプロバイダー ") +
             Provider + " " + std::to_string(Major) + " の提供者が無い";
    return DynamicLibrary(&Invalid);
  }
  void *Handle = nocturneLibraryHandle(Image, Provider);
  auto &G = getGlobals();
  SmartScopedLock<true> Lock(G.SymbolsMutex);
  G.OpenedHandles.AddLibrary(Handle, /*IsProcess*/ false, /*CanClose*/ false);
  return DynamicLibrary(Handle);
}
