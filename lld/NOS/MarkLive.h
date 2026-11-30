//===- MarkLive.h ---------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_MARKLIVE_H
#define LLD_NOS_MARKLIVE_H

#include "Config.h"

namespace lld::nos {

// 不要セクションの削除。根は、エントリーポイント、-u とエクスポートの定義の
// シンボル、プログラムが置き換える名前の定義、RETAIN、宣言、init と fini の
// セクション。残ったセクションの
// リロケーションが指すセクション、参照された名前付きの配列の全部、残った親の
// 子（子が残れば親も残る）を残す。巻き戻しの記録と言語の表は関数のセクションの
// 子なので、関数と一緒に残り、言語の表が指す着地のコードと型の情報も残る。DEBUG と BLOB は根にならず、捨てられていなくて
// 親が残れば残る。
void markLive(Ctx &ctx);

// 部分リンク：捨てたグループの他は全部残す。
void markAllLive(Ctx &ctx);

} // namespace lld::nos

#endif
