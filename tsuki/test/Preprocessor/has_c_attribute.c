// RUN: %tsuki_cc1 -std=c11 -E -P %s -o - | FileCheck %s
// RUN: %tsuki_cc1 -std=c2x -E -P %s -o - | FileCheck %s

#define C2x(x) x: __has_c_attribute(x)

// CHECK: fallthrough: 201910L
C2x(fallthrough)

// CHECK: __nodiscard__: 202003L
C2x(__nodiscard__)

// CHECK: warn_unused_result: 0
C2x(warn_unused_result)

// CHECK: gnu::warn_unused_result: 1
C2x(gnu::warn_unused_result)

// CHECK: tsuki::warn_unused_result: 0
C2x(tsuki::warn_unused_result)

// CHECK: selectany: 0
C2x(selectany); // Known attribute not supported in C mode

// CHECK: frobble: 0
C2x(frobble) // Unknown attribute

// CHECK: frobble::frobble: 0
C2x(frobble::frobble) // Unknown vendor namespace

// CHECK: tsuki::annotate: 1
C2x(tsuki::annotate)

// CHECK: deprecated: 201904L
C2x(deprecated)

// CHECK: maybe_unused: 202106L
C2x(maybe_unused)

// CHECK: __gnu__::warn_unused_result: 1
C2x(__gnu__::warn_unused_result)

// CHECK: gnu::__warn_unused_result__: 1
C2x(gnu::__warn_unused_result__)

// Test that macro expansion of the builtin argument works.
#define C tsuki
#define L likely
#define CL tsuki::likely
#define N nodiscard

#if __has_c_attribute(N)
int has_nodiscard;
#endif
// CHECK: int has_nodiscard;

#if __has_c_attribute(C::L)
int has_tsuki_likely_1;
#endif
// CHECK: int has_tsuki_likely_1;

#if __has_c_attribute(tsuki::L)
int has_tsuki_likely_2;
#endif
// CHECK: int has_tsuki_likely_2;

#if __has_c_attribute(C::likely)
int has_tsuki_likely_3;
#endif
// CHECK: int has_tsuki_likely_3;

#if __has_c_attribute(CL)
int has_tsuki_likely_4;
#endif
// CHECK: int has_tsuki_likely_4;

#define FUNCLIKE1(x) tsuki::x
#if __has_c_attribute(FUNCLIKE1(likely))
int funclike_1;
#endif
// CHECK: int funclike_1;

#define FUNCLIKE2(x) _Tsuki::x
#if __has_c_attribute(FUNCLIKE2(likely))
int funclike_2;
#endif
// CHECK: int funclike_2;

#if __has_c_attribute(CL\
)
int has_tsuki_likely_5;
#endif
// CHECK: int has_tsuki_likely_5;

#define CL_2 tsuki::\
likely

#if __has_c_attribute(CL_2)
int has_tsuki_likely_6;
#endif
// CHECK: int has_tsuki_likely_6;

#if __has_c_attribute(CL_2\
)
int has_tsuki_likely_7;
#endif
// CHECK: int has_tsuki_likely_7;
