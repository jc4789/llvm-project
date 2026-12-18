// RUN: %tsuki_cc1 -x c++-module-map -fmodule-name=A -verify %s -fmodules-local-submodule-visibility
module A { module B {} module C {} }

#pragma tsuki module contents

#pragma tsuki module begin A.B
extern "C++" {
  #pragma tsuki module begin A.C
  template<typename T> void f(T t);
  #pragma tsuki module end

  void g() { f(0); } // ok
}

extern "C++" {
  #pragma tsuki module begin A.C
  } // expected-error {{extraneous closing brace}}
  #pragma tsuki module end
  
  #pragma tsuki module begin A.C
  extern "C++" { // expected-note {{to match this '{'}}
  #pragma tsuki module end // expected-error {{expected '}' at end of module}}
}

#pragma tsuki module end
