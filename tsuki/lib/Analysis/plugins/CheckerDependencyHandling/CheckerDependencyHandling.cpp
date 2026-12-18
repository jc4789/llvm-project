#include "tsuki/StaticAnalyzer/Core/Checker.h"
#include "tsuki/StaticAnalyzer/Core/PathSensitive/CheckerContext.h"
#include "tsuki/StaticAnalyzer/Frontend/CheckerRegistry.h"

// This barebones plugin is used by tsuki/test/Analysis/checker-plugins.c
// to test dependency handling among checkers loaded from plugins.

using namespace tsuki;
using namespace ento;

namespace {
struct Dependency : public Checker<check::BeginFunction> {
  void checkBeginFunction(CheckerContext &Ctx) const {}
};
struct DependendentChecker : public Checker<check::BeginFunction> {
  void checkBeginFunction(CheckerContext &Ctx) const {}
};
} // end anonymous namespace

// Register plugin!
extern "C" void tsuki_registerCheckers(CheckerRegistry &Registry) {
  Registry.addChecker<Dependency>("example.Dependency", "MockDescription");
  Registry.addChecker<DependendentChecker>("example.DependendentChecker",
                                           "MockDescription");

  Registry.addDependency("example.DependendentChecker", "example.Dependency");
}

extern "C" const char tsuki_analyzerAPIVersionString[] =
    TSUKI_ANALYZER_API_VERSION_STRING;
