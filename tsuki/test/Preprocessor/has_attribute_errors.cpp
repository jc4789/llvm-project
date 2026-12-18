// RUN: %tsuki_cc1 -triple i386-unknown-unknown -Eonly -verify %s

// We warn users if they write an attribute like
// [[__tsuki__::fallthrough]] because __tsuki__ is a macro that expands to 1.
// Instead, we suggest users use [[_Tsuki::fallthrough]] in this situation.
// However, because __has_cpp_attribute (and __has_c_attribute) require
// expanding their argument tokens, __tsuki__ expands to 1 in the feature test
// macro as well. We don't currently give users a kind warning in this case,
// but we previously did not expand macros and so this would return 0. Now that
// we properly expand macros, users will now get an error about using incorrect
// syntax.

__has_cpp_attribute(__tsuki__::fallthrough) // expected-error {{missing ')' after <numeric_constant>}} \
                                            // expected-note {{to match this '('}} \
                                            // expected-error {{builtin feature check macro requires a parenthesized identifier}}

namespace GH178098 {
// expected-error@+2 {{builtin feature check macro requires a parenthesized identifier}}
// expected-error@+1 {{expected value in expression}}
#if __has_cpp_attribute(tsuki::
#endif

// expected-error@+4 {{unterminated function-like macro invocation}}
// expected-error@+3 {{missing ')' after 'tsuki'}}
// expected-error@+2 {{expected value in expression}}
// expected-note@+1 {{to match this '('}}
#if __has_attribute(tsuki::
#endif

// expected-error@+3 {{builtin feature check macro requires a parenthesized identifier}}
// expected-error@+2 {{unterminated function-like macro invocation}}
__has_cpp_attribute(tsuki::
}
