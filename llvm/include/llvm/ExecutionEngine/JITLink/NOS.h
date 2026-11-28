//===------- NOS.h - Generic JIT link function for .NOS ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOS のオブジェクト（Nocturne の実行ファイル形式。形は
// llvm/BinaryFormat/nos.h、規則は Nocturne の docs/nos.md）の JIT リンク。
//
// グラフのセクションは、セクションの役割から作る。
// - CODE、CONSTANT、DATA、ZERO は、ファイルのセクションの名前のグラフの
//   セクションに入る。名前付きの配列（名前が C の識別子のセクション）の
//   __section_first_<名前> と __section_end_<名前> は、そのグラフのセクションの
//   先頭と終わり。
// - INIT、FINI、UNWIND、DEBUG は、役割から決まる名前のグラフのセクションに
//   入る：.init_array と .fini_array（priority が NOS_PRIORITY_DEFAULT でなければ、
//   後ろに "." と priority の十進）、.eh_frame、.debug_<DWARF の部分>。この名前
//   は、その役割のセクションだけが使える。プラットフォームと EH フレームの段は、
//   この名前でセクションを探す。
// - TLS_DATA と TLS_ZERO は、TLS ブロックの並び（TLS_DATA を入力の順に、続けて
//   TLS_ZERO を入力の順に）のまま、一つのブロック（NOSTLSTemplateSectionName）
//   に入る。TLS のディスクリプター（TLS_DESCRIPTOR32 の行き先）は、TLS の
//   シンボルごとの 16 byte のブロック（NOSTLSDescriptorSectionName）。
//   スレッドごとの TLS ブロックは実行側が作る：Nocturne の中核のライブラリーの
//   n_tls_module_create がテンプレートから TLS の番号を作り、ディスクリプターの
//   1 語目に解決の関数 __nos_tls_resolve、2 語目に「番号 << 32 | ブロックの中の
//   オフセット」を置く（docs/records/nos-20261127/sekkei.md の 2.6）。それをする
//   のは ORC の orc::NOSThreadLocalPlugin で、埋めないディスクリプターが残れば
//   リンクが失敗する。
// - DECLARATION と BLOB はマップしないので、グラフに入らない。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_EXECUTIONENGINE_JITLINK_NOS_H
#define LLVM_EXECUTIONENGINE_JITLINK_NOS_H

#include "llvm/ExecutionEngine/JITLink/JITLink.h"
#include "llvm/Support/Compiler.h"
#include <optional>

namespace llvm {
namespace object {
class NOSObjectFile;
} // end namespace object

namespace jitlink {

/// 役割が UNWIND のセクションが入るグラフのセクション。
inline constexpr StringRef NOSUnwindSectionName = ".eh_frame";

/// TLS ブロックのテンプレート：TLS ブロックの大きさとアラインメントのブロック
/// 一つで、TLS_DATA の中身（fixup の後）と、残りの 0。マップしない（NoAlloc）。
inline constexpr StringRef NOSTLSTemplateSectionName = "__nos_tls_template";

/// TLS のディスクリプターのブロック（16 byte、読むだけ）が入るグラフのセクション。
/// 作った時は 1 語目が 0、2 語目が TLS ブロックの中のオフセット。
inline constexpr StringRef NOSTLSDescriptorSectionName = "__nos_tls_descriptors";

/// シンボル SymbolIndex がグラフで持つ見え方。グラフの外に見えないもの（未定義、
/// LOCAL、TLS、名前の無いシンボル、セクションとファイルのシンボル、マップしないか
/// DWARF の部分のセクションの中のシンボル）は Scope::Local。ORC の
/// MaterializationUnit の記号は、これで Scope::Local でないもの。
LLVM_ABI Scope getNOSSymbolScope(const object::NOSObjectFile &Obj,
                                 uint32_t SymbolIndex);

/// INIT か FINI のグラフのセクションの役割と priority。
struct NOSStructorSection {
  bool IsFini = false;
  uint32_t Priority = 0;
};

/// グラフのセクションの名前が INIT か FINI のものなら、その役割と priority。
LLVM_ABI std::optional<NOSStructorSection>
getNOSStructorSection(StringRef SectionName);

/// .NOS のオブジェクトから LinkGraph を作る。
///
/// グラフは中身を写さず、バッファーを指す。バッファーはグラフより長く
/// 生きなければならない。
LLVM_ABI Expected<std::unique_ptr<LinkGraph>>
createLinkGraphFromNOSObject(MemoryBufferRef ObjectBuffer,
                             std::shared_ptr<orc::SymbolStringPool> SSP);

/// .NOS のオブジェクトから作ったグラフを JIT リンクする。
LLVM_ABI void link_NOS(std::unique_ptr<LinkGraph> G,
                       std::unique_ptr<JITLinkContext> Ctx);

} // end namespace jitlink
} // end namespace llvm

#endif // LLVM_EXECUTIONENGINE_JITLINK_NOS_H
