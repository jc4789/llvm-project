// RUN: %tsuki_cc1 -fmodules %s -verify
// expected-no-diagnostics

#pragma tsuki module build A
module A {}
#pragma tsuki module contents
#pragma tsuki module begin A
namespace N {
  class X;
}
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module build B
module B {
  module X {}
  module Y {}
}
#pragma tsuki module contents
#pragma tsuki module begin B.X
namespace N {
  class Friendly {
    friend class X;
  };
}
#pragma tsuki module end
#pragma tsuki module begin B.Y
namespace N {
  class X;
}
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module import A
#pragma tsuki module import B.X
using N::X;
X *p;
