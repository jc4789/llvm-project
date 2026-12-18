// RUN: %tsuki %s -S -emit-llvm -target x86_64-unknown-linux -o -

// Test annotation attributes on constructors do not crash.

class Foo {
public:
  [[tsuki::annotate("test")]] Foo() {}
};

Foo foo;
