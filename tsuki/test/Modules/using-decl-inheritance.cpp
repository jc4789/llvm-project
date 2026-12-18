// RUN: rm -rf %t
// RUN: %tsuki_cc1 -x c++ -fmodules -fmodules-local-submodule-visibility -fmodules-cache-path=%t %s -verify
// RUN: %tsuki_cc1 -x c++ -fmodules -fmodules-cache-path=%t %s -verify

// expected-no-diagnostics

#pragma tsuki module build A
  module A { }
#pragma tsuki module contents
#pragma tsuki module begin A
struct A {
   virtual void Foo(double x) const;
};
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module build B
  module B { }
#pragma tsuki module contents
#pragma tsuki module begin B
#pragma tsuki module import A
struct B : A {
   using A::Foo;
   virtual void Foo(double x) const;
};
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module import B

int main() {
  B b;
  b.Foo(1.0);
}

