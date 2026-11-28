//===---- NOSPlatform.h - Utilities for executing .NOS in Orc ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOS のオブジェクト（グラフは llvm/ExecutionEngine/JITLink/NOS.h）を Orc で
// 走らせるプラットフォーム。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_EXECUTIONENGINE_ORC_NOSPLATFORM_H
#define LLVM_EXECUTIONENGINE_ORC_NOSPLATFORM_H

#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ExecutionEngine/Orc/Core.h"
#include "llvm/ExecutionEngine/Orc/ObjectLinkingLayer.h"
#include "llvm/ExecutionEngine/Orc/Shared/ExecutorAddress.h"
#include "llvm/Support/Compiler.h"
#include <mutex>
#include <vector>

namespace llvm {
namespace orc {

/// JIT のコードのスレッドごとの変数（docs/records/nos-20261127/sekkei.md の
/// 2.6）。TLS のディスクリプターを持つグラフごとに、fixup の後に、TLS ブロックの
/// テンプレート（jitlink の NOSTLSTemplateSectionName）から中核のライブラリーの
/// n_tls_module_create で TLS の番号を作り、ディスクリプター（同じく
/// NOSTLSDescriptorSectionName）の 1 語目に解決の関数 __nos_tls_resolve の番地、
/// 2 語目に「番号 << 32 | ブロックの中のオフセット」を書く。番号はグラフの
/// リソースを消す時とリンクが失敗した時に n_tls_module_release で返す。
///
/// 番号もブロックもこのプロセスのものなので、実行側がこのプロセスの中にある時
/// だけ使う（LLJIT は自分で作った SelfExecutorProcessControl の時に足す）。
/// Nocturne の外で組んだ LLVM では、ディスクリプターを持つグラフをエラーにする。
class LLVM_ABI NOSThreadLocalPlugin : public ObjectLinkingLayer::Plugin {
public:
  void modifyPassConfig(MaterializationResponsibility &MR,
                        jitlink::LinkGraph &G,
                        jitlink::PassConfiguration &Config) override;
  Error notifyEmitted(MaterializationResponsibility &MR) override;
  Error notifyFailed(MaterializationResponsibility &MR) override;
  Error notifyRemovingResources(JITDylib &JD, ResourceKey K) override;
  void notifyTransferringResources(JITDylib &JD, ResourceKey DstKey,
                                   ResourceKey SrcKey) override;

private:
  Error createModule(MaterializationResponsibility &MR, jitlink::LinkGraph &G);
  static Error release(ArrayRef<uint32_t> Numbers);

  std::mutex Mutex;
  /// リンク中のグラフの TLS の番号。
  DenseMap<MaterializationResponsibility *, SmallVector<uint32_t, 1>> InFlight;
  /// 出力が済んだグラフの TLS の番号（リソースキーごと）。
  DenseMap<ResourceKey, SmallVector<uint32_t, 1>> Modules;
};

/// INIT と FINI の配列を走らせ、JITDylib ごとに __dso_handle を定義する。実行側に
/// ORC のランタイムを置かず、関数は ExecutorProcessControl で呼ぶ。
///
/// 順は docs/nos.md のとおり：JITDylib の配列は priority の昇順で、同じ priority
/// はオブジェクトを足した順（オブジェクトの中は入力の順）に並び、INIT は前から、
/// FINI は後ろから呼ぶ。C++ のデストラクター
/// は、JIT のコードが __cxa_atexit に JITDylib の __dso_handle を渡すので、
/// 終わりの時に実行側の __cxa_finalize をその __dso_handle で呼ぶ。
class LLVM_ABI NOSPlatform : public Platform {
public:
  static Expected<std::unique_ptr<NOSPlatform>>
  Create(ObjectLinkingLayer &ObjLinkingLayer);

  /// JD と、そのリンクの順にある JITDylib の、まだ走らせていない INIT を、
  /// 依存される JITDylib から走らせる。INIT を持つオブジェクトは、ここで
  /// 実体化する。
  Error initialize(JITDylib &JD);

  /// initialize で INIT を走らせたオブジェクトの終わりを、initialize と逆の
  /// 順に走らせる。JITDylib ごとに、__cxa_finalize を呼んでから FINI を走らせる。
  /// コードを消す前に呼ぶ：呼ばずに消すと、JIT のコードが実行側の
  /// __cxa_atexit に登録したデストラクターが、消えたコードを指したまま残る。
  Error deinitialize(JITDylib &JD);

  Error setupJITDylib(JITDylib &JD) override;
  Error teardownJITDylib(JITDylib &JD) override;
  Error notifyAdding(ResourceTracker &RT,
                     const MaterializationUnit &MU) override;
  Error notifyRemoving(ResourceTracker &RT) override;

private:
  class NOSPlatformPlugin;
  class DSOHandleMaterializationUnit;

  /// INIT か FINI の配列の関数一つ。
  struct Structor {
    bool IsFini = false;
    uint32_t Priority = 0;
    /// 同じ priority の中の順：オブジェクトを足した順と、オブジェクトの中の順。
    uint64_t Object = 0;
    uint32_t Index = 0;
    ExecutorAddr Function;
    ResourceKey Key = 0;
  };

  struct JITDylibState {
    /// まだ実体化していない、INIT か FINI を持つオブジェクトの init のシンボル。
    SymbolLookupSet InitSymbols;
    /// INIT か FINI を持ち、まだリンクしていないオブジェクトの、足した順
    /// （init のシンボルから）。
    DenseMap<SymbolStringPtr, uint64_t> AddOrder;
    /// リンクしたが、まだ INIT を走らせていないオブジェクトの INIT と FINI。
    std::vector<Structor> Pending;
    /// INIT を走らせたオブジェクトの FINI。後ろから呼ぶ。
    std::vector<Structor> Finis;
    /// __dso_handle で __cxa_finalize を呼ぶ関数と、それを持つグラフの
    /// リソースキー（JIT のコードが __dso_handle を参照して実体化した後だけ）。
    ExecutorAddr Finalize;
    ResourceKey FinalizeKey = 0;
  };

  NOSPlatform(ObjectLinkingLayer &ObjLinkingLayer);

  /// JITDylib を、依存される側が先になる順に並べる。
  static std::vector<JITDylib *> dependencyOrder(JITDylib &JD);
  Error runInits(JITDylib &JD);
  Error runFinis(JITDylib &JD);

  ExecutionSession &ES;
  ObjectLinkingLayer &ObjLinkingLayer;
  SymbolStringPtr DSOHandleSymbol;

  /// 下の欄は、この錠の下で使う。
  std::mutex PlatformMutex;
  DenseMap<JITDylib *, JITDylibState> States;
  /// リンク中のオブジェクトの INIT と FINI（出力が済んだら JITDylib に移す）。
  DenseMap<MaterializationResponsibility *, std::vector<Structor>> InFlight;
  /// __dso_handle のグラフを実体化している MaterializationResponsibility と、
  /// そのグラフの __cxa_finalize を呼ぶ関数（割り当ての後）。
  DenseMap<MaterializationResponsibility *, ExecutorAddr>
      DSOHandleResponsibilities;
  /// 次に足すオブジェクトの順。
  uint64_t NextObject = 0;
};

} // end namespace orc
} // end namespace llvm

#endif // LLVM_EXECUTIONENGINE_ORC_NOSPLATFORM_H
