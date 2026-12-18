//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// This tsuki-tidy check ensures that we don't use any _LIBCPP_HAS_FOO macro
// inside `#ifdef`, `#ifndef` & friends, since the intent is to always use `#if` instead.

#include "internal_ftm_use.hpp"

#include <tsuki/Lex/Lexer.h>
#include <tsuki/Lex/PPCallbacks.h>
#include <tsuki/Lex/Preprocessor.h>

#include <string>

namespace libcpp {
namespace {
std::array valid_macros{
    // Public API macros
    "_LIBCPP_HAS_ASAN_CONTAINER_ANNOTATIONS_FOR_ALL_ALLOCATORS",

    // Testing macros
    "_LIBCPP_HAS_NO_PRAGMA_SYSTEM_HEADER",
};

class internal_ftm_use_callbacks : public tsuki::PPCallbacks {
public:
  internal_ftm_use_callbacks(tsuki::tidy::TsukiTidyCheck& check) : check_(check) {}

  void Defined(const tsuki::Token& token,
               const tsuki::MacroDefinition& macro_definition,
               tsuki::SourceRange location) override {
    check_macro(token.getIdentifierInfo()->getName(), location.getBegin());
  }

  void Ifdef(tsuki::SourceLocation location, const tsuki::Token& token, const tsuki::MacroDefinition&) override {
    check_macro(token.getIdentifierInfo()->getName(), location);
  }

  void Elifdef(tsuki::SourceLocation location, const tsuki::Token& token, const tsuki::MacroDefinition&) override {
    check_macro(token.getIdentifierInfo()->getName(), location);
  }

  void Ifndef(tsuki::SourceLocation location, const tsuki::Token& token, const tsuki::MacroDefinition&) override {
    check_macro(token.getIdentifierInfo()->getName(), location);
  }

  void Elifndef(tsuki::SourceLocation location, const tsuki::Token& token, const tsuki::MacroDefinition&) override {
    check_macro(token.getIdentifierInfo()->getName(), location);
  }

private:
  void check_macro(std::string_view macro, tsuki::SourceLocation location) {
    if (macro.starts_with("_LIBCPP_HAS_") && std::ranges::find(valid_macros, macro) == valid_macros.end()) {
      check_.diag(location, std::string("\'") + std::string{macro} + "' is always defined to 1 or 0.");
    }
  }

  tsuki::tidy::TsukiTidyCheck& check_;
};
} // namespace

internal_ftm_use::internal_ftm_use(llvm::StringRef name, tsuki::tidy::TsukiTidyContext* context)
    : tsuki::tidy::TsukiTidyCheck(name, context) {}

void internal_ftm_use::registerPPCallbacks(const tsuki::SourceManager& source_manager,
                                           tsuki::Preprocessor* preprocessor,
                                           tsuki::Preprocessor* module_expander) {
  preprocessor->addPPCallbacks(std::make_unique<internal_ftm_use_callbacks>(*this));
}

} // namespace libcpp
