// RUN: %tsuki_cc1 -std=c++1z -fmodules %s -verify

#pragma tsuki module build baz
  module baz {}
#pragma tsuki module endbuild // baz

#pragma tsuki module build foo
  module foo { module bar {} }
#pragma tsuki module contents
  #pragma tsuki module begin foo.bar
  
    // Can import baz here even though it was created in an outer build.
    #pragma tsuki module import baz
  
    #pragma tsuki module build bar
      module bar {}
    #pragma tsuki module contents
      #pragma tsuki module begin bar
        extern int n;
      #pragma tsuki module end
    #pragma tsuki module endbuild // bar
    
    #pragma tsuki module import bar
    
    constexpr int *f() { return &n; }
  
  #pragma tsuki module end
#pragma tsuki module endbuild // foo

#pragma tsuki module import bar
#pragma tsuki module import foo.bar
static_assert(f() == &n);

#pragma tsuki module build // expected-error {{expected module name}}
#pragma tsuki module build unterminated // expected-error {{no matching '#pragma tsuki module endbuild'}}
