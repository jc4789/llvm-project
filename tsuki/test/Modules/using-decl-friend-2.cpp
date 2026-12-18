// RUN: %tsuki_cc1 -fmodules %s -verify
// expected-no-diagnostics

#pragma tsuki module build A
module A {}
#pragma tsuki module contents
#pragma tsuki module begin A
namespace N { class X; }
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module build B
module B {}
#pragma tsuki module contents
#pragma tsuki module begin B
namespace N { class Friendly { friend class X; }; }
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module build C
module C {}
#pragma tsuki module contents
#pragma tsuki module begin C
#pragma tsuki module import A
void use_X(N::X *p);
#pragma tsuki module import B
// UsingShadowDecl names the friend declaration
using N::X;
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module import B
namespace N { class AlsoFriendly { friend class X; }; }
#pragma tsuki module import A
#pragma tsuki module import C
// The friend declaration from N::Friendly is now the first in the redecl
// chain, so is not ordinarily visible. We need the IDNS of the UsingShadowDecl
// to still consider it to be visible, though.
X *p;
