//===--- NocturneDiagnosticPrinter.h - 構造化した診断の受け手 ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_FRONTEND_NOCTURNEDIAGNOSTICPRINTER_H
#define LLVM_CLANG_FRONTEND_NOCTURNEDIAGNOSTICPRINTER_H

#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/NocturneDiagnostics.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <system_error>

namespace llvm {
class raw_fd_ostream;
} // namespace llvm

namespace clang {
class DiagnosticOptions;
class LangOptions;
class Preprocessor;

namespace nocturne {

/// コンパイラーの一回の起動の診断を、DiagnosticOptions の Format（SARIF か
/// JSON）の一つの文書にして、NocturneDiagnosticsFile（空なら標準エラー）へ書く
/// 受け手。ファイルへは、診断と注記を受けるたびに、その時までの全部を持つ完結
/// した文書にして書く。起動が途中で終わっても、ファイルは完結した文書である。
class StructuredDiagnosticPrinter : public DiagnosticConsumer {
public:
  explicit StructuredDiagnosticPrinter(DiagnosticOptions &Opts);
  ~StructuredDiagnosticPrinter() override;

  /// ファイルを開けなかった理由。開けなかった時、文書は標準エラーへ書く。
  std::error_code openError() const { return OpenError; }

  void BeginSourceFile(const LangOptions &LangOpts,
                       const Preprocessor *PP) override;
  void EndSourceFile() override;
  void HandleDiagnostic(DiagnosticsEngine::Level Level,
                        const Diagnostic &Info) override;

private:
  class Renderer;

  /// 開いている診断（Open）を、文書の今の終わりの項として書く。
  void writeOpen();
  /// 開いている診断を確定した項にする。
  void closeOpen();
  /// 出力の誤りを確かめる。誤りの後は何も書かず、起動を失敗にする。
  void checkOutput();

  DiagnosticOptions &Opts;
  std::error_code OpenError;
  std::unique_ptr<llvm::raw_fd_ostream> File;
  llvm::raw_fd_ostream *OS;
  /// 書いた項を、文書の終わりの前へ戻って書き直せるか（ファイルの時）。
  bool Rewrites = false;
  bool Failed = false;

  DocumentFrame Frame;
  /// 確定した項の終わりの位置（文書の頭からの byte の数）。
  uint64_t Closed = 0;
  bool HasClosed = false;

  /// 注記を受ける、最後の注記でない診断と、その項の文字列。
  std::optional<StructuredDiagnostic> Open;
  std::string OpenText;

  std::unique_ptr<Renderer> Render;
};

} // namespace nocturne
} // namespace clang

#endif // LLVM_CLANG_FRONTEND_NOCTURNEDIAGNOSTICPRINTER_H
