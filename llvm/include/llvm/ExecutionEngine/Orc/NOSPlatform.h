//===-- NOSPlatform.h - Utilities for executing .NOS in ORC -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOBJ のグラフ（jitlink::createLinkGraphFromNOSObject）を走らせる ORC の土台。構築子（docs/nos.md の 3.7 の
// CONSTRUCTORS）を JITDylib ごとに記録して initialize で走らせ、スレッドごとのデータ（3.6）の区画を実行側のプロセスに
// 作る。破棄子は走らせない：破棄子の項は、イメージの表の中の項だけが記録できる（3.7）。巻き戻しの表は、コードを入れる者が
// jitlink::getNOSCodeTables で引き、n_code_install に渡す。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_EXECUTIONENGINE_ORC_NOSPLATFORM_H
#define LLVM_EXECUTIONENGINE_ORC_NOSPLATFORM_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ExecutionEngine/Orc/Core.h"
#include "llvm/ExecutionEngine/Orc/ObjectLinkingLayer.h"
#include "llvm/ExecutionEngine/Orc/Shared/ExecutorAddress.h"
#include "llvm/Support/Compiler.h"
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

namespace llvm {
namespace orc {

class LLJIT;

/// 実行側のプロセスの、JIT のコードのスレッドごとのデータの区画（docs/nos.md の 3.6）。区画は、今あるスレッドと、後で
/// 作るスレッドの全部にある。
class LLVM_ABI NOSThreadAreas {
public:
  virtual ~NOSThreadAreas();

  /// 全部のスレッドに TotalBytes（揃え Align）の区画を作り、頭を Initial、残りを 0 にする。答えは、コードが語
  /// thread_index から読む番号。
  virtual Expected<uint64_t> create(ArrayRef<char> Initial, uint64_t TotalBytes,
                                    uint64_t Align) = 0;

  /// create の答えの区画を、全部のスレッドから外す。
  virtual Error release(uint64_t Index) = 0;
};

class LLVM_ABI NOSPlatform : public Platform {
public:
  /// Layer に Plugin を足す。Areas が無ければ、スレッドごとのデータを持つグラフを断る。
  static Expected<std::unique_ptr<NOSPlatform>>
  Create(ObjectLinkingLayer &Layer,
         std::unique_ptr<NOSThreadAreas> Areas = nullptr);

  Error setupJITDylib(JITDylib &JD) override;
  Error teardownJITDylib(JITDylib &JD) override;
  Error notifyAdding(ResourceTracker &RT,
                     const MaterializationUnit &MU) override;
  Error notifyRemoving(ResourceTracker &RT) override;

  /// JD とそのリンクの順の JITDylib の、初期化のシンボルを持つ物を作らせ、まだ走らせていない構築子を走らせる。順は、
  /// 依存される側の JITDylib から、各 JITDylib の中は足した順、各グラフの中は表の並びの順（docs/nos.md の 3.7）。
  Error initialize(JITDylib &JD);

private:
  class Plugin;

  /// 一つの初期化のシンボルの物（足した MU 一つ）。
  struct Initializer {
    SymbolStringPtr Symbol;
    ResourceKey Key;
    std::vector<ExecutorAddr> Constructors;
  };

  /// 書き換えの後に記録し、出し終えた時に鍵へ移す物。
  struct Emitting {
    std::vector<ExecutorAddr> Constructors;
    std::optional<uint64_t> Area;
  };

  NOSPlatform(ExecutionSession &ES, std::unique_ptr<NOSThreadAreas> Areas);

  Error recordGraph(MaterializationResponsibility &MR, jitlink::LinkGraph &G);
  Error notifyEmitted(MaterializationResponsibility &MR);
  Error notifyFailed(MaterializationResponsibility &MR);
  Error notifyRemovingResources(JITDylib &JD, ResourceKey K);
  void notifyTransferringResources(JITDylib &JD, ResourceKey DstKey,
                                   ResourceKey SrcKey);

  ExecutionSession &ES;
  std::unique_ptr<NOSThreadAreas> Areas;

  std::mutex Mutex;
  DenseMap<JITDylib *, std::vector<Initializer>> Initializers;
  DenseMap<MaterializationResponsibility *, Emitting> InFlight;
  DenseMap<ResourceKey, std::vector<uint64_t>> AreasByKey;
};

/// LLJIT を NOSPlatform に載せる（LLJITBuilder::setPlatformSetUp の形）。土台の JITDylib は作らない。
LLVM_ABI Expected<JITDylibSP>
setUpNOSPlatform(LLJIT &J, std::unique_ptr<NOSThreadAreas> Areas = nullptr);

} // end namespace orc
} // end namespace llvm

#endif // LLVM_EXECUTIONENGINE_ORC_NOSPLATFORM_H
