//===- NOSAttributes.h - .NOS の印を IR で運ぶ名前 -------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// ソースの印（Nocturne の docs/nos.md の 5.3）を、言語の前の段から AsmPrinter
// へ渡す IR の形。エクスポートは、全部の GlobalValue が持つ dllexport の
// storage class で表す（イメージの外へ出る名前で、最適化が消さない）。ほかの
// 印は、関数と大域の変数の文字列の属性で表す。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_IR_NOSATTRIBUTES_H
#define LLVM_IR_NOSATTRIBUTES_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/GlobalVariable.h"
#include "llvm/Support/Compiler.h"
#include <optional>
#include <string>

namespace llvm {
class Module;
class Type;

namespace nos {

/// 出入口（GATE）。値を持たない。
inline constexpr StringLiteral GateAttr = "nocturne-gate";
/// インポート。値は相手のライブラリーの名前。dllexport と共に持てば転送。
inline constexpr StringLiteral ImportAttr = "nocturne-import";
/// 任意のインポート（OPTIONAL）。値を持たない。
inline constexpr StringLiteral OptionalAttr = "nocturne-optional";
/// 呼び出しの形の印（docs/nos.md の 3.5）。値は bytes の小文字の 16 進。
/// 言語の前の段が型から作る。持たない関数の宣言は、コンパイラーが自分で作った
/// 物で、形は IR の型から作る（encodeShape）。
inline constexpr StringLiteral ShapeAttr = "nocturne-shape";
/// 名前の表に書く名前（docs/nos.md の 5.2）。持たない物は IR の名前を書く。
/// 名前が同じで形の違う関数（呼び方の形ごとの入口：native-abi の §0）は、IR では
/// 別の名前を持ち、この属性で同じ名前を書く。
inline constexpr StringLiteral NameAttr = "nocturne-name";
/// 前提の機能（ASSUMED）。値は「,」で区切った機能の名前。
inline constexpr StringLiteral AssumesAttr = "nocturne-assumes";
/// 表の塊。値は表の名前。
inline constexpr StringLiteral TableAttr = "nocturne-table";
/// 関数の任意の道の条件の並び（照らす順）。値は条件を PathSeparator で区切った
/// 物。条件は空白を含まない（docs/nos.md の 3.11、5.3）。基の関数と、その道の
/// 関数が持つ。並びが同じ関数の間の呼び出しは語を通らず、ほかの呼び出しと番地は
/// 語を通る（3.12）。
inline constexpr StringLiteral PathsAttr = "nocturne-paths";
inline constexpr char PathSeparator = ' ';
/// 名前付きのメタデータ。項は !{ptr 基, ptr 道, !"条件"} で、同じ基の項は照らす
/// 順に並ぶ。
inline constexpr StringLiteral PathsMetadata = "nocturne.paths";
/// 名前付きのメタデータ。翻訳単位で [[nocturne::import("<lib>")]] が宣言された
/// extern "C" 関数の !{!"名前", !"ライブラリー"}（任意のインポートは 3 項目に
/// !"optional"）。組み込み関数や最適化で intrinsic へ下がり IR の宣言が消えた後、
/// バックエンドが ExternalSymbol へ戻した時のインポート元を保つ。
inline constexpr StringLiteral DeclaredImportsMetadata =
    "nocturne.declared_imports";
/// モジュールの旗。値はライブラリーの名前で、コンパイラーが自分で作る呼び出し
/// （LLVM の libcall）をそのライブラリーからのインポートにする
/// （docs/nocturne-clang-cli.md の 2.2）。
inline constexpr StringLiteral LibcallImportsFlag = "nocturne-libcall-imports";
/// コンパイラーが出す中核の関数（C++ の実行時の支え、CPU の機能の表）と、user
/// 環境の libcall を持つライブラリー（core.NLIB）。
inline constexpr StringLiteral CoreLibrary = "core";

/// GO の文字列の属性 Kind の値。無ければ std::nullopt。
inline std::optional<StringRef> getAttribute(const GlobalObject &GO,
                                             StringRef Kind) {
  Attribute A;
  if (const auto *F = dyn_cast<Function>(&GO))
    A = F->getFnAttribute(Kind);
  else if (const auto *V = dyn_cast<GlobalVariable>(&GO))
    A = V->getAttribute(Kind);
  if (!A.isValid())
    return std::nullopt;
  return A.getValueAsString();
}

inline void setAttribute(GlobalObject &GO, StringRef Kind,
                         StringRef Value = StringRef()) {
  if (auto *F = dyn_cast<Function>(&GO))
    F->addFnAttr(Kind, Value);
  else if (auto *V = dyn_cast<GlobalVariable>(&GO))
    V->addAttribute(Kind, Value);
}

/// モジュールの旗 LibcallImportsFlag のライブラリー。無ければ std::nullopt。
LLVM_ABI std::optional<StringRef> getLibcallLibrary(const Module &M);

/// GV をインポートするライブラリー。印 ImportAttr を持つ宣言と、旗
/// LibcallImportsFlag のあるモジュールでコンパイラーが自分で作った関数の宣言
/// （形の印を持たない物）がインポートである。ほかは std::nullopt。
LLVM_ABI std::optional<StringRef> getImportLibrary(const GlobalValue &GV);

/// 転送：定義の無い宣言で、エクスポートとインポートの印を共に持つ。
LLVM_ABI bool isForward(const GlobalValue &GV);

/// 関数の任意の道の条件の並び。無ければ空。
LLVM_ABI StringRef getPaths(const Function &F);

/// IR の型で書いた値一つ。SExt と ZExt は、32 bit 以下の整数の符号の印。
struct ShapeValue {
  Type *Ty;
  bool SExt = false;
  bool ZExt = false;
};

/// IR の型から呼び出しの形の印の bytes（docs/nos.md の 3.5）を作る。コンパイラー
/// が自分で作る呼び出しのための物で、値の種類が IR の型から決まらない物
/// （符号の印の無い 32 bit 以下の整数、構造体、配列）があれば std::nullopt。
/// Params は名前のある引数だけで、可変の部分は VarArg で表す。
LLVM_ABI std::optional<std::string>
encodeShape(ShapeValue Result, ArrayRef<ShapeValue> Params, bool VarArg);

/// F の宣言の型と、引数と結果の符号の印から作る。
LLVM_ABI std::optional<std::string> encodeShape(const Function &F);

} // namespace nos
} // namespace llvm

#endif // LLVM_IR_NOSATTRIBUTES_H
