//===--- NOS_x86_64.h - JIT link functions for .NOS/x86-64 ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOS の x86-64 のオブジェクトの JIT リンク。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_EXECUTIONENGINE_JITLINK_NOS_X86_64_H
#define LLVM_EXECUTIONENGINE_JITLINK_NOS_X86_64_H

#include "llvm/ExecutionEngine/JITLink/JITLink.h"
#include "llvm/Support/Compiler.h"

namespace llvm {
namespace jitlink {

/// .NOS の x86-64 のオブジェクトから LinkGraph を作る。
///
/// グラフは中身を写さず、バッファーを指す。バッファーはグラフより長く
/// 生きなければならない。
LLVM_ABI Expected<std::unique_ptr<LinkGraph>>
createLinkGraphFromNOSObject_x86_64(MemoryBufferRef ObjectBuffer,
                                    std::shared_ptr<orc::SymbolStringPool> SSP);

/// .NOS の x86-64 のオブジェクトから作ったグラフを JIT リンクする。
LLVM_ABI void link_NOS_x86_64(std::unique_ptr<LinkGraph> G,
                              std::unique_ptr<JITLinkContext> Ctx);

} // end namespace jitlink
} // end namespace llvm

#endif // LLVM_EXECUTIONENGINE_JITLINK_NOS_X86_64_H
