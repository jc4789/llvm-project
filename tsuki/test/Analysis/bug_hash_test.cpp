// RUN: %tsuki_analyze_cc1 -std=c++11 -analyzer-checker=core,debug.ExprInspection %s -verify

constexpr int tsuki_analyzer_hashDump(int) { return 5; }

void function(int) {
  tsuki_analyzer_hashDump(5); // expected-warning {{debug.ExprInspection$void function(int)$27$tsuki_analyzer_hashDump(5);$Category}}
}

namespace {
void variadicParam(int, ...) {
  tsuki_analyzer_hashDump(5); // expected-warning {{debug.ExprInspection$void (anonymous namespace)::variadicParam(int, ...)$27$tsuki_analyzer_hashDump(5);$Category}}
}
} // namespace

constexpr int f() {
  return tsuki_analyzer_hashDump(5); // expected-warning {{debug.ExprInspection$int f()$34$returntsuki_analyzer_hashDump(5);$Category}}
}

namespace AA {
class X {
  X() {
    tsuki_analyzer_hashDump(5); // expected-warning {{debug.ExprInspection$AA::X::X()$29$tsuki_analyzer_hashDump(5);$Category}}
  }

  static void static_method() {
    tsuki_analyzer_hashDump(5); // expected-warning {{debug.ExprInspection$void AA::X::static_method()$29$tsuki_analyzer_hashDump(5);$Category}}
    variadicParam(5);
  }

  void method() && {
    struct Y {
      inline void method() const & {
        tsuki_analyzer_hashDump(5); // expected-warning {{debug.ExprInspection$void AA::X::method()::Y::method() const &$33$tsuki_analyzer_hashDump(5);$Category}}
      }
    };

    Y y;
    y.method();

    tsuki_analyzer_hashDump(5); // expected-warning {{debug.ExprInspection$void AA::X::method() &&$29$tsuki_analyzer_hashDump(5);$Category}}
  }

  void OutOfLine();

  X &operator=(int) {
    tsuki_analyzer_hashDump(5); // expected-warning {{debug.ExprInspection$X & AA::X::operator=(int)$29$tsuki_analyzer_hashDump(5);$Category}}
    return *this;
  }

  operator int() {
    tsuki_analyzer_hashDump(5); // expected-warning {{debug.ExprInspection$AA::X::operator int()$29$tsuki_analyzer_hashDump(5);$Category}}
    return 0;
  }

  explicit operator float() {
    tsuki_analyzer_hashDump(5); // expected-warning {{debug.ExprInspection$AA::X::operator float()$29$tsuki_analyzer_hashDump(5);$Category}}
    return 0;
  }
};
} // namespace AA

void AA::X::OutOfLine() {
  tsuki_analyzer_hashDump(5); // expected-warning {{debug.ExprInspection$void AA::X::OutOfLine()$27$tsuki_analyzer_hashDump(5);$Category}}
}

void testLambda() {
  []() {
    tsuki_analyzer_hashDump(5); // expected-warning {{debug.ExprInspection$void testLambda()::(lambda)::operator()() const$29$tsuki_analyzer_hashDump(5);$Category}}
  }();
}

template <typename T>
void f(T) {
  tsuki_analyzer_hashDump(5); // expected-warning {{debug.ExprInspection$void f(T)$27$tsuki_analyzer_hashDump(5);$Category}}
}

template <typename T>
struct TX {
  void f(T) {
    tsuki_analyzer_hashDump(5); // expected-warning {{debug.ExprInspection$void TX::f(T)$29$tsuki_analyzer_hashDump(5);$Category}}
  }
};

template <>
void f<long>(long) {
  tsuki_analyzer_hashDump(5); // expected-warning {{debug.ExprInspection$void f(long)$27$tsuki_analyzer_hashDump(5);$Category}}
}

template <>
struct TX<long> {
  void f(long) {
    tsuki_analyzer_hashDump(5); // expected-warning {{debug.ExprInspection$void TX<long>::f(long)$29$tsuki_analyzer_hashDump(5);$Category}}
  }
};

template <typename T>
struct TTX {
  template<typename S>
  void f(T, S) {
    tsuki_analyzer_hashDump(5); // expected-warning {{debug.ExprInspection$void TTX::f(T, S)$29$tsuki_analyzer_hashDump(5);$Category}}
  }
};

void g() {
  // TX<int> and TX<double> is instantiated from the same code with the same
  // source locations. The same error happining in both of the instantiations
  // should share the common hash. This means we should not include the
  // template argument for these types in the function signature.
  // Note that, we still want the hash to be different for explicit
  // specializations.
  TX<int> x;
  TX<double> y;
  TX<long> xl;
  x.f(1);
  xl.f(1);
  f(5);
  f(3.0);
  y.f(2);
  TTX<int> z;
  z.f<int>(5, 5);
  f(5l);
}
