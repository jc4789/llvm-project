//===- Layout.h -----------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// イメージのアドレスの配置。リンカースクリプトは持たない：リージョンは
// セクションの役割から決まり（nos.h の nos_region_kind と nos_role）、並びは
// 入力の順で、名前付きの配列のセクションは続けて置く。
//
//   CODE       CODE、インポートのサンク
//   CONSTANT   CONSTANT、まとめた MERGE、TLS
//   テンプレート、アンワインドの表と索引 RELOCATED
//   リロケーションかインポートを持つ CONSTANT、init、fini、スロット、
//              TLS のディスクリプター、リロケーションを持つ TLS テンプレート
//   DATA       DATA（ファイルの中）、ZERO（0 で埋める部分）
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_LAYOUT_H
#define LLD_NOS_LAYOUT_H

#include "Chunks.h"
#include <vector>

namespace lld::nos {

struct OutputRegion {
  uint32_t kind;               // enum nos_region_kind
  std::vector<Chunk *> chunks; // アドレスの昇順
  uint64_t address = 0;
  uint64_t memoryBytes = 0;
  // ファイルの中の長さ。DATA の 0 で埋める部分を含まない。
  uint64_t fileBytes = 0;
};

struct ImageLayout {
  // アドレスの昇順。空のリージョンは持たない。
  std::vector<OutputRegion> regions;
  uint64_t align = 0;
  uint64_t span = 0;
  nos_range init = {}, fini = {}, tls = {};
  uint64_t tlsBytes = 0, tlsAlign = 0;
  // DWARF の部分ごとの DEBUG のセクション（address は部分の中の位置）。
  std::vector<Section *> dwarf[NOS_DWARF_PUBTYPES + 1];
  uint64_t dwarfBytes[NOS_DWARF_PUBTYPES + 1] = {};
  // ツール用のデータ（address は BLOB_DATA の中の位置）。
  std::vector<Section *> blobs;
  uint64_t blobBytes = 0;

  // address の 1 byte を含むリージョン。無ければ null。
  const OutputRegion *regionAt(uint64_t address) const;
};

// 残ったセクションと合成の塊にアドレスを与える。firstAddress は最初の
// リージョンを置ける一番下のアドレス（.NOS のイメージは 0、UEFI の PE32+ は
// ヘッダーのページの後）。
ImageLayout layoutImage(Ctx &ctx, uint64_t firstAddress);

} // namespace lld::nos

#endif
