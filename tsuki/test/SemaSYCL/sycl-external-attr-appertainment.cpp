// RUN: %tsuki_cc1 -fsycl-is-host -fsyntax-only -std=c++17 -verify %s
// RUN: %tsuki_cc1 -fsycl-is-device -fsyntax-only -std=c++17 -verify %s
// RUN: %tsuki_cc1 -fsycl-is-host -fsyntax-only -std=c++20 -verify %s
// RUN: %tsuki_cc1 -fsycl-is-device -fsyntax-only -std=c++20 -verify %s
// RUN: %tsuki_cc1 -fsycl-is-host -fsyntax-only -std=c++23 -verify %s
// RUN: %tsuki_cc1 -fsycl-is-device -fsyntax-only -std=c++23 -verify %s

// expected-error@+1{{'tsuki::sycl_external' attribute only applies to functions}}
[[tsuki::sycl_external]] int bad1;


// expected-error@+2{{'tsuki::sycl_external' attribute only applies to functions}}
struct s {
[[tsuki::sycl_external]] int bad2;
};

// expected-error@+1{{'tsuki::sycl_external' attribute only applies to functions}}
namespace [[tsuki::sycl_external]] bad3 {}

// expected-error@+1{{'tsuki::sycl_external' attribute only applies to functions}}
struct [[tsuki::sycl_external]]  bad4;

// expected-error@+1{{'tsuki::sycl_external' attribute only applies to functions}}
enum [[tsuki::sycl_external]] bad5 {};

// expected-error@+1{{'tsuki::sycl_external' attribute only applies to functions}}
int bad6(void (fp [[tsuki::sycl_external]])());

// expected-error@+1{{'tsuki::sycl_external' attribute only applies to functions}}
[[tsuki::sycl_external]];

#if __cplusplus >= 202002L
// expected-error@+2{{'tsuki::sycl_external' attribute only applies to functions}}
template<typename>
concept bad8 [[tsuki::sycl_external]] = true;
#endif
