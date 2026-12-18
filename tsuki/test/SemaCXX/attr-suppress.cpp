// RUN: %tsuki_cc1 -std=c++11 -fsyntax-only %s -verify

[[gsl::suppress("globally")]];

namespace N {
[[gsl::suppress("in-a-namespace")]];
}

[[gsl::suppress("readability-identifier-naming")]] void f_() {
  int *p;
  [[gsl::suppress("type", "bounds")]] {
    p = reinterpret_cast<int *>(7);
  }

  [[gsl::suppress]] int x;       // expected-error {{'gsl::suppress' attribute takes at least 1 argument}}
  [[gsl::suppress()]] int y;     // expected-error {{'gsl::suppress' attribute takes at least 1 argument}}
  int [[gsl::suppress("r")]] z;  // expected-error {{'gsl::suppress' attribute cannot be applied to types}}
  [[gsl::suppress(f_)]] float f; // expected-error {{expected string literal as argument of 'suppress' attribute}}
}

union [[gsl::suppress("type.1")]] U {
  int i;
  float f;
};

// This doesn't really suppress anything but why not?
[[tsuki::suppress]];

namespace N {
[[tsuki::suppress("in-a-namespace")]];
} // namespace N

[[tsuki::suppress]] int global = 42;

[[tsuki::suppress]] void foo() {
  [[tsuki::suppress]] int *p;

  [[tsuki::suppress]] int a = 0;           // no-warning
  [[tsuki::suppress()]] int b = 1;         // no-warning
  [[tsuki::suppress("a")]] int c = a + b;  // no-warning
  [[tsuki::suppress("a", "b")]] b = c - a; // no-warning

  [[tsuki::suppress("a", "b")]] if (b == 10) a += 4; // no-warning
  [[tsuki::suppress]] while (true) {}                // no-warning
  [[tsuki::suppress]] switch (a) {                   // no-warning
  default:
    c -= 10;
  }

  int [[tsuki::suppress("r")]] z;
  // expected-error@-1 {{'tsuki::suppress' attribute cannot be applied to types}}
  [[tsuki::suppress(foo)]] float f;
  // expected-error@-1 {{expected string literal as argument of 'suppress' attribute}}
}

class [[tsuki::suppress("type.1")]] V {
  int i;
  float f;
};

// FIXME: There's no good reason why we shouldn't support this case.
// But it doesn't look like tsuki generally supports such attributes yet.
class W : [[tsuki::suppress]] public V { // expected-error{{'tsuki::suppress' attribute cannot be applied to a base specifier}}
};
