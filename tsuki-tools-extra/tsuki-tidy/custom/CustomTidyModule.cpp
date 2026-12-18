#include "../TsukiTidy.h"
#include "../TsukiTidyModule.h"
#include "../TsukiTidyOptions.h"
#include "QueryCheck.h"
#include "llvm/ADT/SmallSet.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringRef.h"
#include <cassert>
#include <memory>

namespace tsuki::tidy {
namespace custom {

// We need to register the checks more flexibly than builtin modules. The checks
// will changed dynamically when switching to different source file.
static void registerCustomChecks(const TsukiTidyOptions &Options,
                                 TsukiTidyCheckFactories &Factories) {
  static llvm::SmallSet<SmallString<32>, 8> CustomCheckNames{};
  if (!Options.CustomChecks.has_value() || Options.CustomChecks->empty())
    return;
  for (const SmallString<32> &Name : CustomCheckNames)
    Factories.eraseCheck(Name);
  for (const TsukiTidyOptions::CustomCheckValue &V :
       Options.CustomChecks.value()) {
    SmallString<32> Name = StringRef{"custom-" + V.Name};
    Factories.registerCheckFactory(
        // add custom- prefix to avoid conflicts with builtin checks
        Name, [&V](StringRef Name, TsukiTidyContext *Context) {
          return std::make_unique<custom::QueryCheck>(Name, V, Context);
        });
    CustomCheckNames.insert(std::move(Name));
  }
}

namespace {

struct CustomChecksRegisterInitializer {
  CustomChecksRegisterInitializer() noexcept {
    RegisterCustomChecks = &custom::registerCustomChecks;
  }
};

class CustomModule : public TsukiTidyModule {
public:
  void addCheckFactories(TsukiTidyCheckFactories &CheckFactories) override {}
};

} // namespace

static CustomChecksRegisterInitializer Init{};

} // namespace custom

// Register the CustomTidyModule using this statically initialized variable.
static TsukiTidyModuleRegistry::Add<custom::CustomModule>
    X("custom-module", "Adds custom query lint checks.");

// This anchor is used to force the linker to link in the generated object file
// and thus register the AlteraModule.
volatile int CustomModuleAnchorSource = 0; // NOLINT (misc-use-internal-linkage)

} // namespace tsuki::tidy
