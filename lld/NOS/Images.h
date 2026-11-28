//===- Images.h -----------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// リンクの入力のイメージ（.NLIB、.NKRN、プロバイダーを提供する .NOS）で、
// オブジェクトとアーカイブに定義の無いシンボルを結ぶ（docs/nos.md の 5.4、
// docs/records/nos-20261127/sekkei.md の 2.2 と 2.11）。
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_IMAGES_H
#define LLD_NOS_IMAGES_H

#include "Config.h"
#include "InputFiles.h"
#include <optional>

namespace lld::nos {

// 入力のイメージの一つの項（エクスポートか転送）。
struct ImageEntry {
  const ImageFile *image;
  uint32_t index; // ImageFile::exports の番号
  const ImageFile::Export &get() const { return image->exports[index]; }
};

// 全部の入力を読み、リンカーの定義を作った後、不要セクションの削除の前に
// 一度だけ呼ぶ：
//   - 自分の --exports の置き換えられる名前（replaceable）への参照を、自分の
//     提供者へのインポートにする。その名前を定義するオブジェクトはエラー。
//   - オブジェクトかアーカイブが定義した名前が、入力のイメージの
//     NOS_EXPORT_REPLACEABLE なら、プログラムの出力は置き換えの項にし、ほかの
//     出力はエラー。NOS_EXPORT_EXCLUSIVE ならエラー。
//   - 参照があって定義の無い名前を、入力のイメージのエクスポートと転送の項で
//     解決し、Symbol::import に書く。二つの入力が提供すればエラー（転送の項と
//     その行き先は重なりに数えない）。
// 結果はシンボルに書くので、後の段（並列に書く段を含む）は読むだけ。
void resolveImages(Ctx &ctx);

// 入力のイメージの中から、name（major）のプロバイダーを提供するイメージ。
// 無ければ null で、index は PROVIDES の番号。
const ImageFile *findProvider(const Ctx &ctx, llvm::StringRef name,
                              uint32_t major, uint32_t &index);

// 入力のイメージの、provider（名前と major）の name の項。転送の項も含む。
std::optional<ImageEntry> findEntry(const Ctx &ctx, llvm::StringRef provider,
                                    uint32_t major, llvm::StringRef name);

} // namespace lld::nos

#endif
