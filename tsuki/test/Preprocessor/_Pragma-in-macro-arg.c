// RUN: %tsuki_cc1 %s -verify -Wconversion

// Don't crash
#define A(desc) _Pragma("tsuki diagnostic push")  _Pragma("tsuki diagnostic ignored \"-Wparentheses\"") _Pragma("tsuki diagnostic pop")
#define B(desc) A(desc)
B(_Pragma("tsuki diagnostic ignored \"-Wparentheses\""))


#define EMPTY(x)
#define INACTIVE(x) EMPTY(x)

#define ID(x) x
#define ACTIVE(x) ID(x)

// This should be ignored..
INACTIVE(_Pragma("tsuki diagnostic ignored \"-Wconversion\""))

#define IGNORE_CONV _Pragma("tsuki diagnostic ignored \"-Wconversion\"") _Pragma("tsuki diagnostic ignored \"-Wconversion\"")

// ..as should this.
INACTIVE(IGNORE_CONV)

#define IGNORE_POPPUSH(Pop, Push, W, D) Push W D Pop
IGNORE_POPPUSH(_Pragma("tsuki diagnostic pop"), _Pragma("tsuki diagnostic push"),
               _Pragma("tsuki diagnostic ignored \"-Wconversion\""), int q = (double)1.0);

int x1 = (double)1.0; // expected-warning {{implicit conversion}}

ACTIVE(_Pragma) ("tsuki diagnostic ignored \"-Wconversion\"")) // expected-error {{_Pragma takes a parenthesized string literal}} \
                                      expected-error {{expected identifier or '('}} expected-error {{expected ')'}} expected-note {{to match this '('}}

// This should disable the warning.
ACTIVE(IGNORE_CONV)

int x2 = (double)1.0;
