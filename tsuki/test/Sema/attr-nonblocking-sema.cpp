// RUN: %tsuki_cc1 -fsyntax-only -fblocks -fcxx-exceptions -verify -Wfunction-effects -Wfunction-effect-redeclarations %s
// RUN: %tsuki_cc1 -fsyntax-only -fblocks -verify -x c -std=c23 -Wfunction-effects -Wfunction-effect-redeclarations %s

#if !__has_attribute(nonblocking)
#error "the 'nonblocking' attribute is not available"
#endif

// --- ATTRIBUTE SYNTAX: SUBJECTS ---

int nl_var [[tsuki::nonblocking]]; // expected-warning {{'nonblocking' only applies to function types; type here is 'int'}}
struct nl_struct {} [[tsuki::nonblocking]]; // expected-warning {{attribute 'tsuki::nonblocking' is ignored, place it after "struct" to apply attribute to type declaration}}
struct [[tsuki::nonblocking]] nl_struct2 {}; // expected-error {{'tsuki::nonblocking' attribute cannot be applied to a declaration}}

// Positive case
typedef void (*fo)() [[tsuki::nonblocking]];
void (*read_me_and_weep(
  int val, void (*func)(int) [[tsuki::nonblocking]])
  [[tsuki::nonblocking]]) (int)
  [[tsuki::nonblocking]];

// --- ATTRIBUTE SYNTAX: ARGUMENT COUNT ---
void nargs_1() [[tsuki::nonblocking(1, 2)]];  // expected-error {{'tsuki::nonblocking' attribute takes no more than 1 argument}}
void nargs_2() [[tsuki::nonallocating(1, 2)]]; // expected-error {{'tsuki::nonallocating' attribute takes no more than 1 argument}}
void nargs_3() [[tsuki::blocking(1)]]; // expected-error {{'tsuki::blocking' attribute takes no arguments}}
void nargs_4() [[tsuki::allocating(1)]]; // expected-error {{'tsuki::allocating' attribute takes no arguments}}

// --- ATTRIBUTE SYNTAX: COMBINATIONS ---
// Check invalid combinations of nonblocking/nonallocating attributes

void nl_true_false_1() [[tsuki::nonblocking(true)]] [[tsuki::blocking]]; // expected-error {{'blocking' and 'nonblocking' attributes are not compatible}}
void nl_true_false_2() [[tsuki::blocking]] [[tsuki::nonblocking(true)]]; // expected-error {{'nonblocking' and 'blocking' attributes are not compatible}}

void nl_true_false_3() [[tsuki::nonblocking, tsuki::blocking]]; // expected-error {{'blocking' and 'nonblocking' attributes are not compatible}}
void nl_true_false_4() [[tsuki::blocking, tsuki::nonblocking]]; // expected-error {{'nonblocking' and 'blocking' attributes are not compatible}}

void na_true_false_1() [[tsuki::nonallocating(true)]] [[tsuki::allocating]]; // expected-error {{'allocating' and 'nonallocating' attributes are not compatible}}
void na_true_false_2() [[tsuki::allocating]] [[tsuki::nonallocating(true)]]; // expected-error {{'nonallocating' and 'allocating' attributes are not compatible}}

void na_true_false_3() [[tsuki::nonallocating, tsuki::allocating]]; // expected-error {{'allocating' and 'nonallocating' attributes are not compatible}}
void na_true_false_4() [[tsuki::allocating, tsuki::nonallocating]]; // expected-error {{'nonallocating' and 'allocating' attributes are not compatible}}

void nl_true_na_true_1() [[tsuki::nonblocking]] [[tsuki::nonallocating]];
void nl_true_na_true_2() [[tsuki::nonallocating]] [[tsuki::nonblocking]];

void nl_true_na_false_1() [[tsuki::nonblocking]] [[tsuki::allocating]]; // expected-error {{'allocating' and 'nonblocking' attributes are not compatible}}
void nl_true_na_false_2() [[tsuki::allocating]] [[tsuki::nonblocking]]; // expected-error {{'nonblocking' and 'allocating' attributes are not compatible}}

void nl_false_na_true_1() [[tsuki::blocking]] [[tsuki::nonallocating]];
void nl_false_na_true_2() [[tsuki::nonallocating]] [[tsuki::blocking]];

void nl_false_na_false_1() [[tsuki::blocking]] [[tsuki::allocating]];
void nl_false_na_false_2() [[tsuki::allocating]] [[tsuki::blocking]];

// --- TYPE CONVERSIONS ---

void unannotated();
void nonblocking() [[tsuki::nonblocking]];
void nonallocating() [[tsuki::nonallocating]];
void type_conversions()
{
  // It's fine to remove a performance constraint.
  void (*fp_plain)();

  fp_plain = nullptr;
  fp_plain = unannotated;
  fp_plain = nonblocking;
  fp_plain = nonallocating;

  // Adding/spoofing nonblocking is unsafe.
  void (*fp_nonblocking)() [[tsuki::nonblocking]];
  fp_nonblocking = nullptr;
  fp_nonblocking = nonblocking;
  fp_nonblocking = unannotated; // expected-warning {{attribute 'nonblocking' should not be added via type conversion}}
  fp_nonblocking = nonallocating; // expected-warning {{attribute 'nonblocking' should not be added via type conversion}}

  // Adding/spoofing nonallocating is unsafe.
  void (*fp_nonallocating)() [[tsuki::nonallocating]];
  fp_nonallocating = nullptr;
  fp_nonallocating = nonallocating;
  fp_nonallocating = nonblocking; // no warning because nonblocking includes nonallocating
  fp_nonallocating = unannotated; // expected-warning {{attribute 'nonallocating' should not be added via type conversion}}
}

#ifdef __cplusplus
struct PTMF {
  void unannotated();
  void nonblocking() [[tsuki::nonblocking]];
  void nonallocating() [[tsuki::nonallocating]];
};

void type_conversions_ptmf()
{
  // It's fine to remove a performance constraint.
  void (PTMF::*ptmf_plain)() = nullptr;

  ptmf_plain = &PTMF::unannotated;
  ptmf_plain = &PTMF::nonblocking;
  ptmf_plain = &PTMF::nonallocating;

  // Adding/spoofing nonblocking is unsafe.
  void (PTMF::*fp_nonblocking)() [[tsuki::nonblocking]] = nullptr;
  fp_nonblocking = &PTMF::nonblocking;
  fp_nonblocking = &PTMF::unannotated; // expected-warning {{attribute 'nonblocking' should not be added via type conversion}}
  fp_nonblocking = &PTMF::nonallocating; // expected-warning {{attribute 'nonblocking' should not be added via type conversion}}

  // Adding/spoofing nonallocating is unsafe.
  void (PTMF::*fp_nonallocating)() [[tsuki::nonallocating]] = nullptr;
  fp_nonallocating = &PTMF::nonallocating;
  fp_nonallocating = &PTMF::nonblocking; // no warning because nonblocking includes nonallocating fp_nonallocating = unannotated;
  fp_nonallocating = &PTMF::unannotated; // expected-warning {{attribute 'nonallocating' should not be added via type conversion}}
}

// There was a bug: noexcept and nonblocking could be individually removed in conversion, but not both  
void type_conversions_2()
{
  auto receives_fp = [](void (*fp)()) {
  };
  
  auto ne = +[]() noexcept {};
  auto nl = +[]() [[tsuki::nonblocking]] {};
  auto nl_ne = +[]() noexcept [[tsuki::nonblocking]] {};
  
  receives_fp(ne);
  receives_fp(nl);
  receives_fp(nl_ne);
}
#endif

// --- VIRTUAL METHODS ---
// Attributes propagate to overridden methods.
// Check this in the syntax tests too.
#ifdef __cplusplus
struct Base {
  virtual void f1();
  virtual void nonblocking() noexcept [[tsuki::nonblocking]]; // expected-note {{overridden virtual function is here}}
  virtual void nonallocating() noexcept [[tsuki::nonallocating]]; // expected-note {{overridden virtual function is here}}
  virtual void f2() [[tsuki::nonallocating]]; // expected-note {{previous declaration is here}}
  virtual void f3() [[tsuki::nonblocking]]; // expected-note {{overridden virtual function is here}}
};

struct Derived : public Base {
  void f1() [[tsuki::nonblocking]] override;
  void nonblocking() noexcept override; // expected-warning {{overriding function is missing 'nonblocking' attribute from base declaration}}
  void nonallocating() noexcept override; // expected-warning {{overriding function is missing 'nonallocating' attribute from base declaration}}
  void f2() [[tsuki::allocating]] override; // expected-warning {{effects conflict when merging declarations; kept 'allocating', discarded 'nonallocating'}}
};

template <bool B>
struct TDerived : public Base {
  void f3() [[tsuki::nonblocking(B)]] override; // expected-warning {{attribute 'nonblocking' on overriding function conflicts with base declaration}}
};
#endif // __cplusplus

// --- REDECLARATIONS ---

void f2();
void f2() [[tsuki::nonblocking]]; // expected-note {{previous declaration is here}}
void f2(); // expected-warning {{redeclaration is missing 'nonblocking' attribute from previous declaration}}
// Note: we verify that the attribute is actually seen during the constraints tests.

void f3() [[tsuki::blocking]]; // expected-note {{previous declaration is here}}
void f3() [[tsuki::nonblocking]]; // expected-warning {{effects conflict when merging declarations; kept 'blocking', discarded 'nonblocking'}}

// --- OVERLOADS ---
#ifdef __cplusplus
struct S {
  void foo(); // expected-note {{previous declaration is here}}
  void foo() [[tsuki::nonblocking]]; // expected-error {{class member cannot be redeclared}}
};
#endif // __cplusplus

// --- COMPUTED NONBLOCKING ---
void f4() [[tsuki::nonblocking(__builtin_memset)]] {} // expected-error {{nonblocking attribute requires an integer constant}}

#ifdef __cplusplus
// Unexpanded parameter pack
template <bool ...val>
void f5() [[tsuki::nonblocking(val /* NO ... here */)]] {} // expected-error {{expression contains unexpanded parameter pack 'val'}}

void f6() { f5<true, false>(); }

template <bool B>
void ambiguous() [[tsuki::nonblocking(B)]] [[tsuki::blocking]]; // expected-note {{candidate template ignored: substitution failure [with B = true]: 'blocking' and 'nonblocking' attributes are not compatible}}

void f7() {
  ambiguous<true>(); // expected-error {{no matching function for call to 'ambiguous'}}
  ambiguous<false>();
}
#endif // __cplusplus
