// RUN: %tsuki_cc1 -std=c++11 -fsyntax-only -verify %s
// expected-no-diagnostics

class Base {
public:
  [[tsuki::not_tail_called]] virtual int foo1();
  virtual int foo2();
  [[tsuki::not_tail_called]] int foo3();
  virtual ~Base() {}
};

class Derived1 : public Base {
public:
  int foo1() override;
  [[tsuki::not_tail_called]] int foo2() override;
  [[tsuki::not_tail_called]] int foo4();
};
