// RUN: %clang_cc1 -fsyntax-only -std=c++23 -Wlifetime-safety -Wno-dangling -verify %s

// An explicit object parameter is an ordinary parameter: the arguments of the
// call line up with the parameter list, with no implicit object in front.

struct Big {
  Big();
  Big(Big &&);
  ~Big();
  int value;
};

struct Builder {
  template <class Self, class T> Self &&on(this Self &&self, int name, T &&t) {
    return static_cast<Self &&>(self);
  }
  template <class Self> Self &&gap(this Self &&self, double width);

  int *pick(this Builder &self, int *a, int *b [[clang::lifetimebound]]);
  void keep(this Builder &self, int name, Big &&consumed);
};

void rvalue_argument_after_the_object() {
  Builder b;
  b.on(3, Big()).gap(1.5).on(4, 5);
  Builder().on(3, Big()).gap(1.5).on(4, [] {});
}

int *unbound_argument() {
  Builder b;
  int local = 0;
  static int kept;
  return b.pick(&local, &kept);
}

int *bound_argument() {
  Builder b;
  int local = 0;
  static int kept;
  return b.pick(&kept, &local); // expected-warning {{stack memory associated with local variable 'local' is returned}} \
                                // expected-note {{returned here}}
}

int moved_argument() {
  Builder b;
  int *p;
  {
    Big big;
    p = &big.value; // expected-warning {{local variable 'big' may not live long enough. This could be a false positive as the storage may have been moved later}}
    b.keep(1, static_cast<Big &&>(big)); // expected-note {{potentially moved here}}
  } // expected-note {{destroyed here}}
  return *p; // expected-note {{later used here}}
}
