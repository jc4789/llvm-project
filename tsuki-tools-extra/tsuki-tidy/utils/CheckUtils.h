#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_UTILS_CHECKUTILS_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_UTILS_CHECKUTILS_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::utils {

/// Emits a configuration diagnostic when a deprecated check alias is enabled
/// and the canonical check name is not also enabled.
inline void diagDeprecatedCheckAlias(TsukiTidyCheck &Check,
                                     const TsukiTidyContext &Context,
                                     StringRef DeprecatedName,
                                     StringRef CanonicalName) {
  if (!Context.isCheckEnabled(DeprecatedName) ||
      Context.isCheckEnabled(CanonicalName))
    return;

  Check.configurationDiag(
      "'%0' check is deprecated and will be removed in a future release; "
      "consider using '%1' instead")
      << DeprecatedName << CanonicalName;
}

} // namespace tsuki::tidy::utils

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_UTILS_CHECKUTILS_H
