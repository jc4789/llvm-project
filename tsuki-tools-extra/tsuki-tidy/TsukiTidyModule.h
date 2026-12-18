//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_TSUKITIDYMODULE_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_TSUKITIDYMODULE_H

#include "TsukiTidyOptions.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Registry.h"
#include <functional>
#include <memory>

namespace tsuki::tidy {

class TsukiTidyCheck;
class TsukiTidyContext;

/// A collection of \c TsukiTidyCheckFactory instances.
///
/// All tsuki-tidy modules register their check factories with an instance of
/// this object.
class TsukiTidyCheckFactories {
public:
  using CheckFactory = std::function<std::unique_ptr<TsukiTidyCheck>(
      StringRef Name, TsukiTidyContext *Context)>;

  /// Registers check \p Factory with name \p Name.
  ///
  /// For all checks that have default constructors, use \c registerCheck.
  void registerCheckFactory(StringRef Name, CheckFactory Factory);

  /// Registers the \c CheckType with the name \p Name.
  ///
  /// This method should be used for all \c TsukiTidyChecks that don't require
  /// constructor parameters.
  ///
  /// For example, if have a tsuki-tidy check like:
  /// \code
  /// class MyTidyCheck : public TsukiTidyCheck {
  ///   void registerMatchers(ast_matchers::MatchFinder *Finder) override {
  ///     ..
  ///   }
  /// };
  /// \endcode
  /// you can register it with:
  /// \code
  /// class MyModule : public TsukiTidyModule {
  ///   void addCheckFactories(TsukiTidyCheckFactories &Factories) override {
  ///     Factories.registerCheck<MyTidyCheck>("myproject-my-check");
  ///   }
  /// };
  /// \endcode
  template <typename CheckType> void registerCheck(StringRef CheckName) {
    registerCheckFactory(CheckName,
                         [](StringRef Name, TsukiTidyContext *Context) {
                           return std::make_unique<CheckType>(Name, Context);
                         });
  }

  void eraseCheck(StringRef CheckName) { Factories.erase(CheckName); }

  /// Create instances of checks that are enabled.
  std::vector<std::unique_ptr<TsukiTidyCheck>>
  createChecks(TsukiTidyContext *Context) const;

  /// Create instances of checks that are enabled for the current Language.
  std::vector<std::unique_ptr<TsukiTidyCheck>>
  createChecksForLanguage(TsukiTidyContext *Context) const;

  using FactoryMap = llvm::StringMap<CheckFactory>;
  FactoryMap::const_iterator begin() const { return Factories.begin(); }
  FactoryMap::const_iterator end() const { return Factories.end(); }
  bool empty() const { return Factories.empty(); }

private:
  FactoryMap Factories;
};

/// A tsuki-tidy module groups a number of \c TsukiTidyChecks and gives
/// them a prefixed name.
class TsukiTidyModule {
public:
  virtual ~TsukiTidyModule() = default;

  /// Implement this function in order to register all \c CheckFactories
  /// belonging to this module.
  virtual void addCheckFactories(TsukiTidyCheckFactories &CheckFactories) = 0;

  /// Gets default options for checks defined in this module.
  virtual TsukiTidyOptions getModuleOptions();
};

using TsukiTidyModuleRegistry = llvm::Registry<TsukiTidyModule>;

} // namespace tsuki::tidy

namespace llvm {
extern template class Registry<tsuki::tidy::TsukiTidyModule>;
} // namespace llvm

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_TSUKITIDYMODULE_H
