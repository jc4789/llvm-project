// RUN: %tsuki_cc1 -fmodules -fmodules-local-submodule-visibility -verify %s
// expected-no-diagnostics
#pragma tsuki module build M
module M { module TDFNodes {} module TDFInterface {} }
#pragma tsuki module contents
  // TDFNodes
  #pragma tsuki module begin M.TDFNodes
  namespace Detail {
     namespace TDF {
        class TLoopManager {};
     }
  }
  namespace Internal {
     namespace TDF {
        using namespace Detail::TDF;
     }
  }
  #pragma tsuki module end

  // TDFInterface
  #pragma tsuki module begin M.TDFInterface
    #pragma tsuki module import M.TDFNodes
      namespace Internal {
        namespace TDF {
          using namespace Detail::TDF;
        }
      }
  #pragma tsuki module end

#pragma tsuki module endbuild

#pragma tsuki module import M.TDFNodes
namespace Internal {
  namespace TDF {
    TLoopManager * use;
  }
}
