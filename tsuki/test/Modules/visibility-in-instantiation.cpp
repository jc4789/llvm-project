// RUN: %tsuki_cc1 -std=c++11 -fmodules %s -verify

#pragma tsuki module build M
  module M { module A {} module B {} module C {} }
#pragma tsuki module contents
  
  #pragma tsuki module begin M.A
    template<typename U> struct X {
      template<typename T> void f();
    };
  #pragma tsuki module end
  
  #pragma tsuki module begin M.B
    template<typename T, typename U = void> struct ST { static void f(); };
  #pragma tsuki module end
  
  #pragma tsuki module begin M.C
    template<typename U> struct X;
    void foo(X<int>);
  #pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module build N
  module N {}
#pragma tsuki module contents
  #pragma tsuki module begin N
    #pragma tsuki module import M.B // not re-exported

    template<typename U> struct X {
      template<typename T> void f();
      template<typename T> void g();
    };

    template<typename U> template<typename T>
    void X<U>::f() {
      ST<T>::f(); // definition and default argument found in M.B
      foo(*this); // found by ADL in M.C
    };

    #pragma tsuki module import M.C // not re-exported
  #pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module import N
void g() {
  X<int>().f<int>();

  ST<int>::f(); // expected-error {{must be imported from module 'M.B'}}
  foo(X<int>()); // expected-error {{must be imported from module 'M.C'}}
  // expected-note@* 2{{declaration here is not visible}}
}
