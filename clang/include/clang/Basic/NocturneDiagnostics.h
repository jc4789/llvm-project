//===--- NocturneDiagnostics.h - 構造化した診断 -----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 構造化した診断（Nocturne の docs/nocturne-clang-cli.md の 2.5 の
// --diagnostics= の json と sarif）の形。コンパイラーの本体（cc1）が起動ごとの
// 文書を書き、ドライバーがそれらと自分の診断を一つの文書にまとめる。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_BASIC_NOCTURNEDIAGNOSTICS_H
#define LLVM_CLANG_BASIC_NOCTURNEDIAGNOSTICS_H

#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/DiagnosticOptions.h"
#include "clang/Basic/LLVM.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/JSON.h"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace clang::nocturne {

/// \p Format が構造化した診断の形（SARIF か JSON）か。
bool isStructured(DiagnosticOptions::TextDiagnosticFormat Format);

/// この起動の診断が、Nocturne の構造化した文書（docs/nocturne-clang-cli.md の
/// 2.5）になるか：JSON はその文書だけの形式で、SARIF は Nocturne のコンパイラーが
/// 文書のファイルを名指した時。名指しの無い SARIF は、上流の SARIF の出力である。
bool writesStructuredDocument(const DiagnosticOptions &Opts);

/// ファイルの中の位置。
struct SourcePosition {
  uint64_t Line = 0;   ///< 1 から数える行。
  uint64_t Column = 0; ///< 1 から数える、行の頭からの Unicode の符号点の数。
  uint64_t Offset = 0; ///< 0 から数える、ファイルの頭からの byte の数。
};

/// 診断が指す点。
struct SourcePoint {
  std::string File;
  SourcePosition At;
  /// 行の指示（#line）が決めたファイルの名前と行。物理の位置と同じ時は空と 0。
  std::string PresumedFile;
  uint64_t PresumedLine = 0;
};

/// ファイルの中の範囲。End は範囲の後の最初の位置。
struct SourceSpan {
  std::string File;
  SourcePosition Begin;
  SourcePosition End;
};

/// 直しの案の一つの書き換え：Removed を消し、そこに Inserted を置く。
struct SourceEdit {
  SourceSpan Removed;
  std::string Inserted;
};

/// 診断の場所に至る段（取り込み、モジュールの取り込み、モジュールのビルド）。
struct SourceContext {
  enum class Kind { Include, Import, ModuleBuild };
  Kind How = Kind::Include;
  std::string Module; ///< Import と ModuleBuild のモジュールの名前。
  std::optional<SourcePoint> Where;
};

/// 一つの診断。
struct StructuredDiagnostic {
  DiagnosticsEngine::Level Level = DiagnosticsEngine::Error;
  std::string Message;
  std::string Id;       ///< 診断の種類の安定な名前。無ければ空。
  std::string Warning;  ///< この診断を制御する警告の名前。無ければ空。
  std::string Category; ///< 診断の分類の名前。無ければ空。
  std::optional<SourcePoint> Where;
  std::vector<SourceSpan> Ranges;
  std::vector<SourceEdit> Fixes; ///< 全部を合わせて一つの直しの案。
  std::vector<SourceContext> Context; ///< 外側の段から内側の段へ。
  std::vector<StructuredDiagnostic> Notes; ///< 注記。注記は注記を持たない。
};

/// \p Info の、場所に依らない部分（水準、文、名前、警告、分類）。
StructuredDiagnostic describe(DiagnosticsEngine::Level Level,
                              const Diagnostic &Info);

/// \p D を、\p Format の文書の項（JSON は diagnostics の要素、SARIF は result）
/// にする。
llvm::json::Value toItem(DiagnosticOptions::TextDiagnosticFormat Format,
                         const StructuredDiagnostic &D);

/// コンパイラーの一回の起動の \p Format の文書の、項の前（Head）と後（Tail）。
/// 項は Head と Tail の間に "," で区切って並べる。
struct DocumentFrame {
  std::string Head;
  std::string Tail;
};
DocumentFrame documentFrame(DiagnosticOptions::TextDiagnosticFormat Format);

/// ドライバー自身の診断（場所を持たない）を覚える受け手。注記は、前の注記でない
/// 診断に付ける。
class DriverDiagnosticsCollector : public DiagnosticConsumer {
public:
  void HandleDiagnostic(DiagnosticsEngine::Level Level,
                        const Diagnostic &Info) override;

  ArrayRef<StructuredDiagnostic> diagnostics() const { return Diagnostics; }

private:
  std::vector<StructuredDiagnostic> Diagnostics;
};

/// cc1 の部分のファイル（\p FragmentPaths。書いた順。無いファイルは飛ばす）と
/// ドライバーの診断を、\p Format（SARIF か JSON）の一つの文書にまとめ、\p OutPath
/// （空なら標準エラー）へ書く。並びはドライバーの診断、部分のファイルの順。
/// 読めない部分のファイルは飛ばして文書を書き、その誤りを返す。
llvm::Error writeStructuredDiagnostics(
    DiagnosticOptions::TextDiagnosticFormat Format,
    ArrayRef<std::string> FragmentPaths,
    const DriverDiagnosticsCollector &Driver, StringRef OutPath);

} // namespace clang::nocturne

#endif // LLVM_CLANG_BASIC_NOCTURNEDIAGNOSTICS_H
