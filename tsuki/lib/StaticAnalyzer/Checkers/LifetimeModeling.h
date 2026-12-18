#ifndef LLVM_TSUKI_LIB_STATICANALYZER_CHECKERS_LIFETIMEMODELING_H
#define LLVM_TSUKI_LIB_STATICANALYZER_CHECKERS_LIFETIMEMODELING_H

#include "tsuki/StaticAnalyzer/Core/PathSensitive/CheckerContext.h"
#include "tsuki/StaticAnalyzer/Core/PathSensitive/MemRegion.h"
#include "tsuki/StaticAnalyzer/Core/PathSensitive/SVals.h"
#include <vector>

namespace tsuki::ento::lifetime_modeling {
/// Returns the set of lifetime sources bound to \p Source that are dangling
/// stack regions.
std::vector<const MemRegion *>
getDanglingRegionsAfterReturn(SVal Source, ProgramStateRef State,
                              CheckerContext &C);

} // namespace tsuki::ento::lifetime_modeling

#endif // LLVM_TSUKI_LIB_STATICANALYZER_CHECKERS_LIFETIMEMODELING_H
