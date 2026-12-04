//===- NOSCondition.h - .NOS の道の条件と機能の並び -------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 関数の任意の道の条件と、前提の機能の並び（Nocturne の docs/nos.md の 5.3）の
// 読み方。名前の決まり（3.11）は、木の common/nos_read.h の
// nos_machine_name_valid が持つ。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_BINARYFORMAT_NOSCONDITION_H
#define LLVM_BINARYFORMAT_NOSCONDITION_H

#include "common/nos_read.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"

namespace llvm::nos {

/// 道の条件を読んだ物。
struct Condition {
  /// 機能の名前（docs/nos.md の 3.11）。
  SmallVector<StringRef, 8> Features;
  /// cpu:<CPU の型の名前>。並べると、いずれかの型（一つの型ごとに CHOICES の
  /// 項になる）。
  SmallVector<StringRef, 2> CPUs;
  /// tune:<調律の名前>。無ければ空。
  StringRef Tune;
};

inline bool isMachineName(StringRef Name) {
  return nos_machine_name_valid(
      reinterpret_cast<const uint8_t *>(Name.data()), Name.size());
}

/// 「,」で区切った機能の名前の並び（印 assumes）を Out に読む。誤りなら、その
/// わけを返す。
inline const char *parseFeatureList(StringRef Text,
                                    SmallVectorImpl<StringRef> &Out) {
  if (Text.empty())
    return "the list is empty";
  SmallVector<StringRef, 8> Items;
  Text.split(Items, ',');
  for (StringRef Item : Items) {
    if (!isMachineName(Item))
      return "a feature name is empty, is not UTF-8, or contains a control "
             "character, white space, ',' or ':'";
    Out.push_back(Item);
  }
  return nullptr;
}

/// 道の条件（機能の名前、cpu:<型>、tune:<調律> を「,」で区切った並び）を Out に
/// 読む。誤りなら、そのわけを返す。tune: は、型を条件に持つ道にだけ書ける
/// （型に合わせた調律は、その型の道でだけ使う）。
inline const char *parseCondition(StringRef Text, Condition &Out) {
  static constexpr StringLiteral CPUPrefix = "cpu:";
  static constexpr StringLiteral TunePrefix = "tune:";
  if (Text.empty())
    return "the condition is empty";
  SmallVector<StringRef, 8> Items;
  Text.split(Items, ',');
  for (StringRef Item : Items) {
    if (Item.consume_front(CPUPrefix)) {
      if (!isMachineName(Item))
        return "a CPU type name is not a valid name";
      Out.CPUs.push_back(Item);
    } else if (Item.consume_front(TunePrefix)) {
      if (!isMachineName(Item))
        return "a tuning name is not a valid name";
      if (!Out.Tune.empty())
        return "'tune:' appears more than once";
      Out.Tune = Item;
    } else {
      if (!isMachineName(Item))
        return "a feature name is empty, is not UTF-8, or contains a control "
               "character, white space, ',' or ':'";
      Out.Features.push_back(Item);
    }
  }
  if (!Out.Tune.empty() && Out.CPUs.empty())
    return "'tune:' needs a 'cpu:' type in the same condition";
  if (Out.Features.empty() && Out.CPUs.empty())
    return "the condition names no feature and no CPU type";
  return nullptr;
}

} // namespace llvm::nos

#endif // LLVM_BINARYFORMAT_NOSCONDITION_H
